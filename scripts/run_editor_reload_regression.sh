#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
source "$ROOT/scripts/editor_regression_helpers.sh"
GODOT="${GODOT:-$ROOT/Godot_v4.6.1-stable_linux.x86_64}"
TIMEOUT_SECS="${TIMEOUT_SECS:-120}"
OUT_DIR="${OUT_DIR:-$(mktemp -d "${TMPDIR:-/tmp}/vg-editor-reload-XXXXXX")}"
RENDER_MODE="${RENDER_MODE:-headless}"
IMPORT_BACKTRACE="${IMPORT_BACKTRACE:-0}"

if [[ ! -x "$GODOT" ]]; then
	echo "ERROR: GODOT must name an executable engine" >&2
	exit 1
fi
if [[ "$IMPORT_BACKTRACE" != 0 && "$IMPORT_BACKTRACE" != 1 ]]; then
	echo "ERROR: IMPORT_BACKTRACE must be 0 or 1" >&2
	exit 1
fi
if [[ "$IMPORT_BACKTRACE" == 1 ]] && ! command -v gdb >/dev/null 2>&1; then
	echo "ERROR: IMPORT_BACKTRACE=1 requires gdb" >&2
	exit 1
fi
case "$RENDER_MODE" in
	headless)
		engine_args=(--headless)
		import_mode_args=()
		;;
	graphical)
		engine_args=(--rendering-method gl_compatibility --audio-driver Dummy)
		import_mode_args=(--headless)
		;;
	*) echo "ERROR: RENDER_MODE must be headless or graphical" >&2; exit 1 ;;
esac
mkdir -p "$OUT_DIR"
OUT_DIR="$(cd "$OUT_DIR" && pwd)"
cd "$ROOT"
for name in native-probe brotato_vg brotato3d; do
	if [[ -e "$OUT_DIR/$name" || -L "$OUT_DIR/$name" ]]; then
		echo "ERROR: use a fresh OUT_DIR; $OUT_DIR/$name already exists" >&2
		exit 1
	fi
done

bootstrap() {
	local project="$1"
	mkdir -p "$project/addons" "$project/.godot"
	prepare_editor_regression_addon "$project"
}

run_engine() {
	local project="$1" log="$2"
	shift 2
	local launcher=("$GODOT")
	if [[ "$IMPORT_BACKTRACE" == 1 && " $* " == *" --import "* ]]; then
		launcher=(gdb --batch --return-child-result
			-ex 'set pagination off'
			-ex 'handle SIGSEGV stop print nopass'
			-ex 'handle SIGABRT stop print nopass'
			-ex run -ex 'thread apply all bt 32'
			--args "$GODOT" --disable-crash-handler)
	fi
	if ! timeout "$TIMEOUT_SECS" "${launcher[@]}" "${engine_args[@]}" --path "$project" "$@" > "$log" 2>&1; then
		echo "FAIL: engine failed or timed out; see $log" >&2
		tail -n 20 "$log" >&2
		exit 1
	fi
	if grep -Eq 'HOT-RELOAD-SELFTEST.*FAIL:|HOT-RELOAD-SELFTEST.*[1-9][0-9]* failed|signal 11|SIGSEGV|malloc\(\)|double free|Parser Error|SCRIPT ERROR' "$log"; then
		echo "FAIL: fatal or script diagnostic; see $log" >&2
		exit 1
	fi
}

probe="$OUT_DIR/native-probe"
bootstrap "$probe"
cat > "$probe/project.godot" <<'PROJECT'
config_version=5
[application]
config/name="VG Hot Reload Regression"
run/main_scene="res://main.tscn"
[rendering]
renderer/rendering_method="gl_compatibility"
PROJECT
printf '[gd_scene format=3]\n[node name="Probe" type="Node"]\n' > "$probe/main.tscn"
VG_HOT_RELOAD_SELFTEST=1 run_engine "$probe" "$OUT_DIR/native-probe.log" --quit
if ! grep -Fq '[HOT-RELOAD-SELFTEST] RESULTS: 9 passed, 0 failed' "$OUT_DIR/native-probe.log"; then
	echo "FAIL: native probe did not complete all nine checks" >&2
	exit 1
fi
if grep -Eq '^ERROR:|leaked at exit|were leaked' "$OUT_DIR/native-probe.log"; then
	echo "FAIL: native probe produced errors or teardown leaks; see $OUT_DIR/native-probe.log" >&2
	exit 1
fi
echo "PASS: native reload-all/queued-reload/lifetime checks"

for sample in brotato_vg brotato3d; do
	project="$OUT_DIR/$sample"
	mkdir -p "$project"
	git ls-files -z "samples/games/$sample" |
		tar --null -T - -cf - |
		tar -xf - -C "$project" --strip-components=3
	bootstrap "$project"
	log="$OUT_DIR/$sample-import.log"
	run_engine "$project" "$log" "${import_mode_args[@]}" --editor --import
	if ! grep -Eq '\[ DONE \].*loading_editor_layout' "$log"; then
		echo "FAIL: $sample did not complete editor loading; see $log" >&2
		exit 1
	fi
	if ! grep -Eq '\.vg::VisualGasicScript::' "$project/.godot/editor/filesystem_cache10"; then
		echo "FAIL: $sample editor cache does not recognize VG scripts; see $log" >&2
		exit 1
	fi
	for font in Kenney_Mini_Square.ttf Kenney_Pixel.ttf; do
		remap="$project/assets/fonts/$font.import"
		if [[ ! -s "$remap" ]]; then
			echo "FAIL: $sample did not generate an import remap for $font; see $log" >&2
			exit 1
		fi
		artifact="$(sed -n 's|^path="res://\(\.godot/imported/[^"]*\.fontdata\)"$|\1|p' "$remap")"
		if [[ -z "$artifact" || ! -s "$project/$artifact" ]]; then
			echo "FAIL: $sample did not generate imported font data for $font; see $log" >&2
			exit 1
		fi
	done
	if grep -Eq 'No loader found for resource: res://assets/fonts/Kenney_Pixel\.ttf|Failed loading resource: res://themes/default_theme\.tres|Error loading custom project theme' "$log"; then
		echo "FAIL: $sample cold import could not defer the custom theme until its font was imported; see $log" >&2
		exit 1
	fi
	runtime_log="$OUT_DIR/$sample-runtime.log"
	run_engine "$project" "$runtime_log" --quit-after 60
	if grep -Eq '^ERROR:|SCRIPT ERROR' "$runtime_log"; then
		echo "FAIL: $sample game startup did not load its imported theme cleanly; see $runtime_log" >&2
		exit 1
	fi
	echo "PASS: pristine $sample import and themed game startup completed ($RENDER_MODE)"
	# Editor teardown diagnostics are retained and not counted as clean shutdown.
	grep -E '^ERROR:|leaked at exit|were leaked|Canceling suspended' "$log" || true
done
echo "RESULTS: 3/3 reload regressions and both Brotato theme startups passed; logs retained in $OUT_DIR"
