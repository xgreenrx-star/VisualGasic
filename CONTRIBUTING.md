# Contributing to VisualGasic

We welcome contributions to VisualGasic! This document provides guidelines for contributing to the project.

## Table of Contents
1. [Getting Started](#getting-started)
2. [Development Setup](#development-setup)
3. [Coding Standards](#coding-standards)
4. [Testing Guidelines](#testing-guidelines)
5. [Documentation](#documentation)
6. [Pull Request Process](#pull-request-process)
7. [Versioning & Releases](#versioning--releases)

## Getting Started

### Prerequisites
- Godot 4.6.1+ installed
- SCons build system (`pip install scons`)
- Git with submodules support
- Modern C++ compiler (GCC 9+, Clang 10+, MSVC 2019+)

### Development Environment Setup
```bash
# Clone the repository with submodules
git clone --recursive https://github.com/xgreenrx-star/VisualGasic.git
cd VisualGasic

# Build in debug mode for development
scons platform=linux target=template_debug dev=yes

# Run tests
scons test
```

## Development Setup

### Project Structure
```
src/
├── visual_gasic_*.h/.cpp    # Core language implementation
├── visual_gasic_repl.*      # Interactive REPL system
├── visual_gasic_gpu.*       # GPU computing features
├── visual_gasic_lsp.*       # Language server protocol
├── visual_gasic_debugger.*  # Advanced debugging tools
└── visual_gasic_ecs.*       # Entity component system
```

### Build Configuration
- **Debug builds**: Include full debugging info and assertions
- **Release builds**: Optimized for performance
- **Test builds**: Include test harness and coverage reporting

### Build systems (two, intentionally)
- **SCons** (`SConstruct`) is the primary build for the GDExtension itself.
  Produces `addons/visual_gasic/bin/libvisualgasic.*`. Use this for everyday
  development: `scons platform=linux target=editor`.
- **CMake** (`CMakeLists.txt`) is a test-only harness, gated behind
  `-DBUILD_TESTS=ON`. It compiles the parser/tokenizer standalone binaries
  under `tools/` so they can be fuzzed and unit-tested without Godot.
  Do not use it for shipping builds.

**Experimental VM flag (contributors only):** `scons platform=linux target=editor tagged_stack=1` enables the tagged operand-stack prototype (`VG_TAGGED_STACK`). Run selftest with `VG_STACKVALUE_SELFTEST=1` in the environment. Not for production — see [docs/vm_tagged_stack_migration.md](docs/vm_tagged_stack_migration.md).

### Addon layout & the sync script
The canonical addon lives at **`addons/visual_gasic/`** and every demo and
game project holds a relative symlink to it. Edit the canonical copy; all
projects see the change immediately.

```bash
scripts/sync_addons.sh status    # show every project and its state
scripts/sync_addons.sh check     # CI-friendly: exit 1 if any copy drifts
scripts/sync_addons.sh convert   # replace real-dir copies with symlinks
scripts/sync_addons.sh restore   # inverse, for packaging
```

CI runs `sync_addons.sh check` on every push. Do not commit a real-directory
addon copy under `samples/`, `engine_lab/`, or `test_proj/`.

## Corpus Examples

The [corpus](corpus/) directory contains a curated collection of hand-audited VisualGasic programs intended as **reference material for human readers** and **high-quality training data for language models**. Every file is intentionally small (20–60 lines), idiomatic, and self-contained.

### Contributing a Corpus Example

We accept high-quality corpus contributions. The bar is high: every example must be:

1. **Idiomatic** — Uses standard VG patterns and best practices
2. **Audited** — Verified to compile and run correctly
3. **Self-contained** — No external files or setup required
4. **Small** — Typically 20–60 lines of VG code
5. **Well-commented** — Clear purpose stated at the top

### Example Template

Each corpus file follows this structure:

```vb
' One-line description of what this example demonstrates.
' Optional: Additional context or teaching points.

Sub Main()
    ' Your VG code here
    Print "Example output"
End Sub

' Expected output:
' Example output
```

### Where to Contribute

- **Basics** (types, variables, I/O) → `corpus/01_basics/`
- **Control flow** (If/For/While/Select) → `corpus/02_control_flow/`
- **Strings** (search, split, format) → `corpus/03_strings/`
- **Arrays** (sort, search, iterate) → `corpus/04_arrays/`
- **Dictionaries** (lookup, grouping) → `corpus/05_dictionaries/`
- **Classes** (inheritance, properties, generics) → `corpus/06_classes/`
- **File I/O** (read, write, parse) → `corpus/07_file_io/`
- **Math** (sequences, geometry, stats) → `corpus/08_math/`
- **State Machines** (game patterns) → `corpus/09_state_machines/`
- **Godot Integration** (signals, nodes, events) → `corpus/10_godot_integration/`

### Running Your Example

Test your example before submitting:

```bash
./vg run corpus/01_basics/my_example.vg
```

Or open in the IDE and press F5. The output must match the `Expected output:` comment exactly.

### What We Accept

✅ **Yes** — A clear example of a single feature (even if similar examples exist)  
✅ **Yes** — Progressive difficulty (simple version, then with more features)  
✅ **Yes** — Real-world patterns (caching, validation, round-robin assignment)  
❌ **No** — Obscure language edge cases (we favor common patterns)  
❌ **No** — Dense, clever code (readability > cleverness)  
❌ **No** — Code that requires external files or user input  

**See [corpus/README.md](corpus/README.md) for the full corpus philosophy and licensing.**

## Coding Standards

### C++ Style Guide
- **Indentation**: 4 spaces, no tabs
- **Naming**:
  - Classes: `PascalCase` (e.g., `VisualGasicParser`)
  - Functions/Methods: `snake_case` (e.g., `parse_expression`)
  - Variables: `snake_case` (e.g., `token_list`)
  - Constants: `UPPER_SNAKE_CASE` (e.g., `MAX_RECURSION_DEPTH`)
- **Headers**: Use include guards (`#ifndef`/`#define`/`#endif`)
- **Documentation**: Doxygen-style comments for public APIs

### Example Code Style
```cpp
/**
 * Parses a Visual Basic expression from tokens
 * @param tokens List of tokens to parse
 * @return Parsed expression node or nullptr on error
 */
ExpressionNode* VisualGasicParser::parse_expression(const Vector<Token>& tokens) {
    if (tokens.is_empty()) {
        return nullptr;
    }
    
    // Implementation here
    return result;
}
```

### VisualGasic Language Style
- **Keywords**: PascalCase (e.g., `Sub`, `Function`, `End`)
- **Variables**: camelCase or PascalCase (both supported)
- **Indentation**: 4 spaces recommended
- **Comments**: Use `'` for single-line comments

```vb
' Example VisualGasic code style
Function CalculateSum(Of T)(numbers As T()) As T
    Dim result As T = 0
    For Each num As T In numbers
        result += num
    Next
    Return result
End Function
```

## Testing Guidelines

### Test Categories
1. **Unit Tests**: Test individual functions and classes
2. **Integration Tests**: Test component interactions
3. **Language Tests**: Test VisualGasic language features
4. **Performance Tests**: Benchmark critical operations

### Running Tests
```bash
# Run all tests
scons test

# Run specific test category
scons test category=unit
scons test category=integration
scons test category=language

# Run with coverage reporting
scons test coverage=yes
```

### Writing Tests

To check what a VG command returns, add a `test_contract_*.vg` fixture under
`test_proj/test_suite/`. Use a literal label such as `Check("Val/text-prefix",
Val("42 cats") = 42)`, print `PASS: <label>` or `FAIL: <label>` once per case,
and print `TEST_COMPLETE` only after all cases have run. Assert the actual value,
and the type or error number where the public contract specifies it. Test both
literal and runtime-provided inputs: a compiler-folded call can behave
differently from the same call on a variable.

```bash
python3 scripts/run_command_contracts.py --report /tmp/vg-command-contracts.json
```

Add `--canvas-report` to include [rendered results](#image-and-rendered-graphics-contracts).

This check runs in CI and is required by the tag release workflow. The JSON
distinguishes failures from commands without a dedicated behavior case. Its
inventory combines editor help with a curated supplement from the manuals.
Use `--require-all` to fail on inventory gaps as well as failing cases. A pass
does not mean all overloads or all platforms are covered. In particular,
enabling Tier 3 is not proof that a particular call ran in native code. Keep
broader fuzzing and end-to-end tests alongside these explicit contracts.

#### Image and rendered graphics contracts

`test_contract_images.vg` checks RGBA pixels, full-buffer image mutations,
PNG save/load round-trips, sprite palette baking, and QB framebuffer behavior.
It runs with the normal headless command runner:

```bash
python3 scripts/run_command_contracts.py --filter test_contract_images.vg \
  --report /tmp/vg-images-contracts.json
```

Canvas drawing and GPU texture readback need a real renderer, not Godot's
headless dummy renderer. The separate `run_canvas_contracts.gd` host captures a
320x240 SubViewport, checks pixels through the VG fixture, mutates the scene,
and checks the next rendered image. `test_fixture_canvas.vg` covers canvas
geometry, text ink, texture overloads and updates, and redraw replacement;
`test_fixture_qb_present.vg` checks actual QB64 framebuffer presentation.
On Linux with Xvfb and software OpenGL already installed:

```bash
# Import the two-by-two SVG resource through Godot's normal asset importer.
./Godot_v4.6.1-stable_linux.x86_64 --headless --editor --path test_proj --import
xvfb-run -a python3 scripts/run_canvas_contracts.py \
  --report /tmp/vg-canvas-contracts.json --capture-dir /tmp/vg-canvas-captures
python3 -m unittest discover -s scripts -p 'test_canvas_contracts.py'
```

The rendered runner reuses the command runner's literal-label discovery,
result validation, `TEST_COMPLETE` requirement, and all four execution modes.
User data is isolated per fixture and mode using `XDG_DATA_HOME` on Linux.
Pass that report to the command runner with `--canvas-report` to credit the
rendered cases in the command inventory; any rendered failure then fails the
command run too. CI does this. Use exact literal command labels, including leading
underscores and QB command suffixes, so GET/PUT, Point, and QB64 commands
receive their own inventory credit. `_Height` is asserted through QB64 cases
but has no standalone editor-help inventory entry. Neither selecting
`tier3_enabled` nor observing a draw proves native JIT execution.

```cpp
// tests/test_parser.cpp
#include "test_framework.h"
#include "../src/visual_gasic_parser.h"

TEST_CASE("Parser should handle basic expressions") {
    VisualGasicParser parser;
    Vector<Token> tokens = tokenize("x + y");
    
    ExpressionNode* result = parser.parse_expression(tokens);
    
    REQUIRE(result != nullptr);
    REQUIRE(result->type == EXPR_BINARY_OP);
    REQUIRE(result->op == "+");
}
```

## Documentation

### API Documentation
- Use Doxygen comments for all public APIs
- Include parameter descriptions and return values
- Provide usage examples for complex functions

### User Documentation
- Update relevant `.md` files in `docs/`
- Include code examples with explanations
- Test all examples to ensure they work

### Inline Comments
- Explain complex algorithms and business logic
- Document non-obvious design decisions
- Use TODO/FIXME comments for future improvements

## Pull Request Process

### Before Submitting
1. **Create a feature branch**: `git checkout -b feature/your-feature-name`
2. **Write tests**: Ensure new features have appropriate test coverage
3. **Update documentation**: Include relevant documentation updates
4. **Run tests locally**: Ensure all tests pass
5. **Check code style**: Run linting and formatting checks

### Pull Request Guidelines
1. **Clear title**: Describe what the PR does in one line
2. **Detailed description**: Explain the changes and motivation
3. **Breaking changes**: Clearly mark any breaking changes
4. **Testing**: Describe how you tested the changes
5. **Documentation**: List any documentation updates needed

### PR Template

When submitting a pull request, use this template:

```markdown
**Description:**
Brief description of changes

**Type of Change:**
- [ ] Bug fix (non-breaking change)
- [ ] New feature (non-breaking change)
- [ ] Breaking change (fix or feature that would cause existing functionality to not work)
- [ ] Documentation update

**Testing:**
- [ ] Tests pass locally
- [ ] Added tests for new functionality
- [ ] Manual testing performed

**Documentation:**
- [ ] Documentation updated
- [ ] Examples added/updated
- [ ] API docs updated

**Checklist:**
- [ ] Code follows project style guidelines
- [ ] Self-review of code completed
- [ ] Comments added for complex areas
- [ ] No new warnings introduced
```

### Review Process
1. **Automated checks**: CI/CD pipeline runs tests and style checks
2. **Code review**: Maintainers review code quality and design
3. **Testing**: Changes are tested on multiple platforms
4. **Approval**: PR approved by maintainers
5. **Merge**: Changes merged to main branch

## Advanced Contributions

### Adding New Language Features
1. **Design document**: Create RFC for significant changes
2. **AST updates**: Extend AST nodes if needed
3. **Parser changes**: Update parser to handle new syntax
4. **Runtime support**: Implement execution logic
5. **Tests and docs**: Comprehensive testing and documentation

### Performance Improvements
1. **Benchmarking**: Establish baseline performance
2. **Profiling**: Identify bottlenecks
3. **Implementation**: Make targeted improvements
4. **Validation**: Verify improvements with benchmarks
5. **Regression testing**: Ensure no performance regressions

### Integration Features
1. **API design**: Design clean, extensible APIs
2. **Error handling**: Robust error handling and recovery
3. **Documentation**: Comprehensive usage examples
4. **Platform testing**: Test on all supported platforms

## Getting Help

### Looking for Something to Work On?

Check the [ROADMAP.md](ROADMAP.md) for planned features with implementation notes:

**High Priority Features**:
- Watch Window - Variable monitoring during debugging
- Snap-to-Grid - Form designer alignment tools  
- IntelliSense - Code completion for VB6 keywords
- Breakpoint Conditions - Conditional expressions
- Call Stack Panel - Visual debugging navigation

Each feature includes:
- Detailed specifications
- Files to modify
- Existing infrastructure to leverage
- Integration points

### Communication Channels
- **Issues**: GitHub Issues for bug reports and feature requests
- **Discussions**: GitHub Discussions for general questions
- **Discord**: Join our community Discord server
- **Facebook**: [Visual Gasic on Facebook](https://www.facebook.com/profile.php?id=61590509923862)
- **Email**: Contact maintainers directly for sensitive issues

### Resources
- [Godot GDExtension Documentation](https://docs.godotengine.org/en/stable/tutorials/scripting/gdextension/index.html)
- [VisualGasic Language Reference](docs/VisualGasic_Language_Reference.md)
- [Documentation hub](docs/DOCS.md)

Thank you for contributing to VisualGasic! 🚀
## Versioning & Releases

VisualGasic follows [Semantic Versioning 2.0.0](https://semver.org/) with
dotted pre-release suffixes:

- **`vMAJOR.MINOR.PATCH`** for stable releases (e.g. `v5.1.0`).
- **`vMAJOR.MINOR.PATCH-beta.N`** for previews (e.g. `v5.1.0-beta.1`).
- **`vMAJOR.MINOR.PATCH-rc.N`** for release candidates.

The patch digit is **never** repurposed to mean "beta number" — pre-release
information always lives in the suffix. See
[`docs/release/RELEASE_PROCESS.md`](docs/release/RELEASE_PROCESS.md) for the full policy, the bump
rules, and the step-by-step tagging / publishing workflow.
