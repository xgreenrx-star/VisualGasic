#include "visual_gasic_instance.h"
#include "vg_engine_builtins.h"
#include "visual_gasic_collection.h"
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/scene_tree_timer.hpp>
#include <godot_cpp/core/math.hpp>

namespace {
template <typename Visitor>
void visit_ast_blocks(Statement *statement, Visitor visit) {
	switch (statement->type) {
		case STMT_IF: {
			auto *s = static_cast<IfStatement *>(statement);
			visit(s->then_branch); visit(s->else_branch); break;
		}
		case STMT_FOR: visit(static_cast<ForStatement *>(statement)->body); break;
		case STMT_FOR_EACH: visit(static_cast<ForEachStatement *>(statement)->body); break;
		case STMT_WHILE: visit(static_cast<WhileStatement *>(statement)->body); break;
		case STMT_DO: visit(static_cast<DoStatement *>(statement)->body); break;
		case STMT_WITH: visit(static_cast<WithStatement *>(statement)->body); break;
		case STMT_TRY: {
			auto *s = static_cast<TryStatement *>(statement);
			visit(s->try_block); visit(s->catch_block); visit(s->finally_block); break;
		}
		case STMT_SELECT:
			for (CaseBlock *block : static_cast<SelectStatement *>(statement)->cases) visit(block->body);
			break;
		case STMT_OSCILLATE: visit(static_cast<OscillateStatement *>(statement)->body); break;
		case STMT_REPEAT: visit(static_cast<RepeatStatement *>(statement)->body); break;
		case STMT_CYCLE: visit(static_cast<CycleStatement *>(statement)->body); break;
		default: break;
	}
}

void scan_expr_calls(ExpressionNode *expr, Vector<String> &calls);
void scan_stmt_calls(Statement *statement, Vector<String> &calls);

void scan_expr_calls(ExpressionNode *expr, Vector<String> &calls) {
	if (!expr) return;
	switch (expr->type) {
		case ExpressionNode::EXPRESSION_CALL: {
			auto *call = static_cast<CallExpression *>(expr);
			if (!call->method_name.is_empty() && !calls.has(call->method_name)) calls.push_back(call->method_name);
			scan_expr_calls(call->base_object, calls);
			for (ExpressionNode *arg : call->arguments) scan_expr_calls(arg, calls);
			break;
		}
		case ExpressionNode::BINARY_OP: {
			auto *bin = static_cast<BinaryOpNode *>(expr);
			scan_expr_calls(bin->left, calls);
			scan_expr_calls(bin->right, calls);
			break;
		}
		case ExpressionNode::UNARY_OP:
			scan_expr_calls(static_cast<UnaryOpNode *>(expr)->operand, calls);
			break;
		case ExpressionNode::MEMBER_ACCESS:
			scan_expr_calls(static_cast<MemberAccessNode *>(expr)->base_object, calls);
			break;
		case ExpressionNode::ARRAY_ACCESS: {
			auto *aa = static_cast<ArrayAccessNode *>(expr);
			if (aa->base && aa->base->type == ExpressionNode::VARIABLE) {
				String name = static_cast<VariableNode *>(aa->base)->name;
				if (!calls.has(name)) calls.push_back(name);
			}
			scan_expr_calls(aa->base, calls);
			for (ExpressionNode *idx : aa->indices) scan_expr_calls(idx, calls);
			break;
		}
		case ExpressionNode::EXPRESSION_IIF: {
			auto *iif = static_cast<IIfNode *>(expr);
			scan_expr_calls(iif->condition, calls);
			scan_expr_calls(iif->true_part, calls);
			scan_expr_calls(iif->false_part, calls);
			break;
		}
		case ExpressionNode::OPTIONAL_ACCESS: {
			auto *opt = static_cast<OptionalAccessExpression *>(expr);
			scan_expr_calls(opt->object_expression, calls);
			for (ExpressionNode *arg : opt->arguments) scan_expr_calls(arg, calls);
			break;
		}
		case ExpressionNode::NEW: {
			auto *n = static_cast<NewNode *>(expr);
			for (ExpressionNode *arg : n->args) scan_expr_calls(arg, calls);
			break;
		}
		default:
			break;
	}
}

void scan_stmt_calls(Statement *statement, Vector<String> &calls) {
	if (!statement) return;
	if (statement->type == STMT_CALL) {
		auto *call = static_cast<CallStatement *>(statement);
		if (!call->method_name.is_empty() && !calls.has(call->method_name)) calls.push_back(call->method_name);
		scan_expr_calls(call->base_object, calls);
		for (ExpressionNode *arg : call->arguments) scan_expr_calls(arg, calls);
	} else if (statement->type == STMT_ASSIGNMENT) {
		auto *assign = static_cast<AssignmentStatement *>(statement);
		scan_expr_calls(assign->target, calls);
		scan_expr_calls(assign->value, calls);
	} else if (statement->type == STMT_PRINT) {
		auto *print = static_cast<PrintStatement *>(statement);
		scan_expr_calls(print->expression, calls);
		for (ExpressionNode *arg : print->extra_expressions) scan_expr_calls(arg, calls);
	} else if (statement->type == STMT_RETURN) {
		scan_expr_calls(static_cast<ReturnStatement *>(statement)->return_value, calls);
	} else if (statement->type == STMT_AWAIT) {
		scan_expr_calls(static_cast<AwaitStatement *>(statement)->expression, calls);
	} else if (statement->type == STMT_IF) {
		auto *s = static_cast<IfStatement *>(statement);
		scan_expr_calls(s->condition, calls);
		for (Statement *child : s->then_branch) scan_stmt_calls(child, calls);
		for (Statement *child : s->else_branch) scan_stmt_calls(child, calls);
		return;
	}
	visit_ast_blocks(statement, [&](const Vector<Statement *> &body) {
		for (Statement *child : body) scan_stmt_calls(child, calls);
	});
}

void scan_await(const Vector<Statement *> &statements, bool &has_await, Vector<String> &locals, Vector<String> *declarations = nullptr) {
	for (Statement *statement : statements) {
		if (!statement) continue;
		if (statement->type == STMT_AWAIT) has_await = true;
		if (statement->type == STMT_DIM) {
			String name = static_cast<DimStatement *>(statement)->variable_name;
			locals.push_back(name);
			if (declarations) declarations->push_back(name);
		}
		if (statement->type == STMT_FOR) locals.push_back(static_cast<ForStatement *>(statement)->variable_name);
		if (statement->type == STMT_FOR_EACH) {
			auto *s = static_cast<ForEachStatement *>(statement);
			locals.push_back(s->variable_name);
			if (!s->index_variable_name.is_empty()) locals.push_back(s->index_variable_name);
		}
		if (statement->type == STMT_TRY) {
			String name = static_cast<TryStatement *>(statement)->catch_var_name;
			if (!name.is_empty()) locals.push_back(name);
			if (!name.is_empty() && declarations) declarations->push_back(name);
		}
		visit_ast_blocks(statement, [&](const Vector<Statement *> &body) { scan_await(body, has_await, locals, declarations); });
	}
}

bool task_finished(Object *task) {
	return (bool)task->call("get_is_complete") ||
			(task->has_method("get_is_failed") && (bool)task->call("get_is_failed")) ||
			(task->has_method("get_is_cancelled") && (bool)task->call("get_is_cancelled"));
}
}

void vg_collect_declared_names(const Vector<Statement *> &statements, Vector<String> &names) {
	bool has_await = false;
	Vector<String> locals;
	scan_await(statements, has_await, locals, &names);
}

const VisualGasicInstance::AstAwaitInfo &VisualGasicInstance::get_ast_await_info(SubDefinition *function) {
	if (!ast_await_info.has(function)) {
		AstAwaitInfo info;
		for (const Parameter &parameter : function->parameters) info.locals.push_back(parameter.name);
		if (function->type == SubDefinition::TYPE_FUNCTION) info.locals.push_back(function->name);
		Vector<String> declarations = info.locals;
		scan_await(function->statements, info.has_await, info.locals, &declarations);
		ast_await_info.insert(function, info);
		if (!info.has_await) {
			Vector<String> calls;
			for (Statement *statement : function->statements) scan_stmt_calls(statement, calls);
			for (const String &call_name : calls) {
				SubDefinition *callee = nullptr;
				if (script.is_valid() && script->ast_root) {
					for (SubDefinition *candidate : script->ast_root->subs) {
						if (candidate && candidate->name.nocasecmp_to(call_name) == 0) {
							callee = candidate;
							break;
						}
					}
				}
				if (!callee) callee = find_imported_sub(call_name);
				if (callee && callee != function && get_ast_await_info(callee).has_await) {
					info.has_await = true;
					break;
				}
			}
			if (info.has_await) ast_await_info[function] = info;
		}
		Vector<String> unique;
		for (const String &name : info.locals) {
			bool module_global = false;
			if (!declarations.has(name) && script.is_valid() && script->ast_root) {
				for (VariableDefinition *variable : script->ast_root->variables) {
					if (variable->name.nocasecmp_to(name) == 0) { module_global = true; break; }
				}
			}
			if (module_global) continue;
			if (!unique.has(name)) unique.push_back(name);
		}
		info.locals = unique;
		ast_await_info[function] = info;
	}
	return ast_await_info[function];
}

bool VisualGasicInstance::suspend_ast_coroutine(AstCoroutine &coroutine, const Variant &awaited) {
	Node *node = Object::cast_to<Node>(owner);
	if (!node || !node->is_inside_tree()) {
		raise_error("Await requires an owner inside a SceneTree", 5);
		return false;
	}
	Object *source = nullptr;
	StringName signal_name;
	Ref<SceneTreeTimer> timer;
	if (awaited.get_type() == Variant::SIGNAL) {
		Signal signal = awaited;
		source = signal.get_object();
		signal_name = signal.get_name();
	} else if (awaited.get_type() == Variant::INT || awaited.get_type() == Variant::FLOAT) {
		double seconds = awaited;
		if (!Math::is_finite(seconds) || seconds < 0) {
			raise_error("Await duration must be a finite nonnegative number of seconds", 5);
			return false;
		}
		timer = node->get_tree()->create_timer(seconds);
		source = timer.ptr();
		signal_name = "timeout";
	} else if (awaited.get_type() == Variant::OBJECT) {
		source = awaited;
		if (source && (source->get_class() == "GDScriptFunctionState" ||
				String(source->get_class()).contains("FunctionState"))) {
			const int64_t state_id = (int64_t)source->get_instance_id();
			if (gdscript_function_await_results.has(state_id)) {
				return false;
			}
			coroutine.awaited = awaited;
			signal_name = "completed";
		} else if (source && source->has_method("get_is_complete")) {
			if (task_finished(source)) {
				if (source->has_method("get_is_failed") && (bool)source->call("get_is_failed")) {
					raise_error(String(source->call("get_error")), 5);
				} else if (source->has_method("get_is_cancelled") && (bool)source->call("get_is_cancelled")) {
					raise_error("Await task was cancelled", 5);
				}
				return false;
			}
			coroutine.awaited = awaited;
			signal_name = "completed";
		}
	}
	if (!source || signal_name == StringName() || !source->has_signal(signal_name)) {
		raise_error("Await expects a Signal, timer duration, or task with a completed signal", 13);
		return false;
	}
	coroutine.locals.clear();
	for (const String &name : coroutine.local_names) {
		if (variables.has(name)) coroutine.locals[name] = variables[name];
	}
	coroutine.contexts = with_stack;
	coroutine.error = error_state;
	ast_coroutines.push_back(coroutine);
	if (!connect_await_signal(source, signal_name, coroutine.id, true)) {
		ast_coroutines.remove_at(ast_coroutines.size() - 1);
		raise_error("Cannot connect Await continuation", 5);
		return false;
	}
	// Completion may race the connection; a second dispatch is harmless once
	// the waiter list for this signal has already been consumed.
	if (coroutine.awaited.get_type() == Variant::OBJECT && source && source->has_method("get_is_complete") && task_finished(source)) {
		Array packed;
		packed.push_back((int64_t)source->get_instance_id());
		packed.push_back(String(signal_name));
		Callable(owner, "_vg_dispatch_await").bind(packed).call_deferred();
	}
	return true;
}

bool VisualGasicInstance::connect_await_signal(Object *source, const StringName &signal_name, int64_t id, bool is_ast) {
	if (!owner || !source || signal_name == StringName()) return false;
	const uint64_t source_id = source->get_instance_id();
	for (int i = 0; i < await_signal_waits.size(); i++) {
		if (await_signal_waits[i].source_id == source_id && await_signal_waits[i].signal_name == signal_name) {
			if (is_ast) await_signal_waits.write[i].ast_ids.push_back(id);
			else await_signal_waits.write[i].bytecode_ids.push_back(id);
			return true;
		}
	}
	AwaitSignalWait wait;
	wait.source_id = source_id;
	wait.signal_name = signal_name;
	if (is_ast) wait.ast_ids.push_back(id);
	else wait.bytecode_ids.push_back(id);
	await_signal_waits.push_back(wait);
	Array packed;
	packed.push_back((int64_t)source_id);
	packed.push_back(String(signal_name));
	Callable callback = Callable(owner, "_vg_dispatch_await").bind(packed);
	Error err = source->connect(signal_name, callback, Object::CONNECT_ONE_SHOT);
	if (err != OK) {
		await_signal_waits.remove_at(await_signal_waits.size() - 1);
		return false;
	}
	return true;
}

void VisualGasicInstance::dispatch_await_signal(int64_t source_id, const StringName &signal_name, const Variant &completed_value) {
	gdscript_function_await_results[source_id] = completed_value;
	int found = -1;
	for (int i = 0; i < await_signal_waits.size(); i++) {
		if (await_signal_waits[i].source_id == (uint64_t)source_id && await_signal_waits[i].signal_name == signal_name) {
			found = i;
			break;
		}
	}
	if (found < 0) return;
	AwaitSignalWait wait = await_signal_waits[found];
	await_signal_waits.remove_at(found);
	for (int i = 0; i < wait.bytecode_ids.size(); i++) {
		_resume_coroutine(wait.bytecode_ids[i]);
	}
	for (int i = 0; i < wait.ast_ids.size(); i++) {
		resume_ast_coroutine(wait.ast_ids[i]);
	}
}

void VisualGasicInstance::resume_ast_coroutine(int64_t id) {
	int index = -1;
	for (int i = 0; i < ast_coroutines.size(); i++) if (ast_coroutines[i].id == id) { index = i; break; }
	if (index < 0) return;
	AstCoroutine coroutine = ast_coroutines[index];
	ast_coroutines.remove_at(index);
	if (coroutine.join_target_id != 0) {
		Variant joined;
		if (await_completed_results.has(coroutine.join_target_id)) {
			joined = await_completed_results[coroutine.join_target_id];
		}
		coroutine.call_record.push_back({joined, true});
		coroutine.replaying_calls = true;
		coroutine.call_replay_cursor = 0;
		coroutine.join_target_id = 0;
	}
	Dictionary previous;
	for (const String &name : coroutine.local_names) {
		if (variables.has(name)) previous[name] = variables[name];
		if (coroutine.locals.has(name)) variables[name] = coroutine.locals[name];
		else variables.erase(name);
	}
	SubDefinition *previous_sub = current_sub;
	ErrorState previous_error = error_state;
	Vector<Variant> previous_contexts = with_stack;
	String previous_source = debug_bc_source_file;
	current_sub = coroutine.function;
	error_state = coroutine.error;
	with_stack = coroutine.contexts;
	debug_bc_source_file = coroutine.source_file;
	if (coroutine.awaited.get_type() == Variant::OBJECT) {
		Object *task = coroutine.awaited;
		if (task && task->has_method("get_is_failed") && (bool)task->call("get_is_failed")) {
			raise_error(String(task->call("get_error")), 5);
		} else if (task && task->has_method("get_is_cancelled") && (bool)task->call("get_is_cancelled")) {
			raise_error("Await task was cancelled", 5);
		}
		coroutine.awaited = Variant();
	}
	run_ast_coroutine(coroutine);
	if (error_state.has_error && error_state.mode == ErrorState::NONE) report_unhandled_error(coroutine.function->name);
	if (!ast_coroutine_still_suspended(coroutine.id)) {
		complete_await_coroutine(coroutine.id, ast_function_result(coroutine.function));
	}
	for (const String &name : coroutine.local_names) {
		if (previous.has(name)) variables[name] = previous[name];
		else variables.erase(name);
	}
	current_sub = previous_sub;
	error_state = previous_error;
	with_stack = previous_contexts;
	debug_bc_source_file = previous_source;
}

void VisualGasicInstance::run_ast_coroutine(AstCoroutine &coroutine) {
	AstCoroutine *previous_active = active_ast_coroutine;
	active_ast_coroutine = &coroutine;
	auto push_body = [&](const Vector<Statement *> &body) {
		AstAwaitFrame frame;
		frame.statements = body;
		coroutine.frames.push_back(frame);
	};
	// Try frames in phase 1 (running their try_block) can catch an error.
	// Published on top of the caller's depth so raise_error() logs a caught
	// error as handled; restored on return (including an Await suspension).
	struct TryDepthGuard {
		int &ref; int prev;
		TryDepthGuard(int &r) : ref(r), prev(r) {}
		~TryDepthGuard() { ref = prev; }
	} _try_depth_guard(active_try_depth);
	auto sync_try_depth = [&]() {
		int live = 0;
		for (int i = 0; i < coroutine.frames.size(); i++) {
			const AstAwaitFrame &f = coroutine.frames[i];
			if (f.control && f.control->type == STMT_TRY && f.phase == 1) live++;
		}
		active_try_depth = _try_depth_guard.prev + live;
	};
	sync_try_depth();
	while (!coroutine.frames.is_empty()) {
		const int top = coroutine.frames.size() - 1;
		AstAwaitFrame &frame = coroutine.frames.write[top];
		if (!frame.control) {
			if (vg_goto_pending()) {
				int idx = 0;
				if (!vg_goto_adjust(frame.statements, idx)) {
					coroutine.frames.remove_at(top);
					continue;
				}
				frame.index = idx;
			}
			if (top == 0 && error_state.has_error && error_state.mode == ErrorState::GOTO_LABEL) {
				if (coroutine.function->label_map.has(error_state.label)) {
					frame.index = (int)coroutine.function->label_map[error_state.label];
					error_state.has_error = false;
				} else {
					error_state.mode = ErrorState::NONE;
					raise_error("Error handler label not found: " + error_state.label, 5);
				}
			}
			if (error_state.has_error && error_state.mode == ErrorState::RESUME_NEXT) error_state.has_error = false;
			if (error_state.has_error || frame.index >= frame.statements.size()) {
				coroutine.frames.remove_at(top);
				continue;
			}
			Statement *statement = frame.statements[frame.index++];
			if (!statement) continue;
			debug_state.current_line = statement->line;
			debug_state.merged_line = statement->line;
			if (!coroutine.replaying_calls) {
				coroutine.call_record.clear();
				coroutine.call_replay_cursor = 0;
			} else {
				coroutine.call_replay_cursor = 0;
			}
			if (statement->type == STMT_AWAIT) {
				ExpressionNode *await_expr = static_cast<AwaitStatement *>(statement)->expression;
				const bool from_call = await_expr && (await_expr->type == ExpressionNode::EXPRESSION_CALL ||
						await_expr->type == ExpressionNode::ARRAY_ACCESS);
				Variant awaited = evaluate_expression(await_expr);
				if (ast_join_pending) {
					ast_join_pending = false;
					frame.index--;
					active_ast_coroutine = previous_active;
					return;
				}
				if (!error_state.has_error && from_call && awaited.get_type() != Variant::SIGNAL) {
					Object *task = awaited.get_type() == Variant::OBJECT ? Object::cast_to<Object>(awaited) : nullptr;
					const bool recognized_task = task && (task->has_method("get_is_complete") || task->has_method("get_is_running") ||
							task->get_class() == "GDScriptFunctionState" || String(task->get_class()).contains("FunctionState"));
					if (!recognized_task) {
						coroutine.replaying_calls = false;
						coroutine.call_record.clear();
						coroutine.call_replay_cursor = 0;
						continue;
					}
				}
				if (!error_state.has_error && suspend_ast_coroutine(coroutine, awaited)) {
					active_ast_coroutine = previous_active;
					return;
				}
			} else if (statement->type == STMT_IF) {
				auto *s = static_cast<IfStatement *>(statement);
				bool condition = evaluate_expression(s->condition).booleanize();
				if (ast_join_pending) {
					ast_join_pending = false;
					frame.index--;
					active_ast_coroutine = previous_active;
					return;
				}
				if (!error_state.has_error) push_body(condition ? s->then_branch : s->else_branch);
				coroutine.replaying_calls = false;
				coroutine.call_record.clear();
			} else if (statement->type == STMT_FOR || statement->type == STMT_FOR_EACH ||
					statement->type == STMT_WHILE || statement->type == STMT_DO ||
					statement->type == STMT_TRY || statement->type == STMT_WITH) {
				AstAwaitFrame control;
				control.control = statement;
				coroutine.frames.push_back(control);
			} else if (statement->type == STMT_SELECT) {
				auto *s = static_cast<SelectStatement *>(statement);
				Variant value = evaluate_expression(s->expression);
				if (ast_join_pending) {
					ast_join_pending = false;
					frame.index--;
					active_ast_coroutine = previous_active;
					return;
				}
				for (CaseBlock *block : s->cases) {
					bool match = block->is_else;
					for (int j = 0; !match && j < block->values.size(); j++) {
						Variant candidate = evaluate_expression(block->values[j]);
						String op = j < block->comparison_ops.size() ? block->comparison_ops[j] : String();
						if (op.is_empty() && j < block->range_ends.size() && block->range_ends[j]) {
							Variant end = evaluate_expression(block->range_ends[j]);
							match = (double)value >= (double)candidate && (double)value <= (double)end;
						} else {
							Variant::Operator operation = Variant::OP_EQUAL;
							if (op == ">") operation = Variant::OP_GREATER;
							if (op == "<") operation = Variant::OP_LESS;
							if (op == ">=") operation = Variant::OP_GREATER_EQUAL;
							if (op == "<=") operation = Variant::OP_LESS_EQUAL;
							if (op == "<>") operation = Variant::OP_NOT_EQUAL;
							Variant result; bool valid = false;
							Variant::evaluate(operation, value, candidate, result, valid);
							match = valid && result.booleanize();
						}
					}
					if (match) { push_body(block->body); break; }
				}
			} else {
				bool nested_await = false;
				Vector<String> ignored;
				visit_ast_blocks(statement, [&](const Vector<Statement *> &body) { scan_await(body, nested_await, ignored); });
				if (nested_await) raise_error("Await is not supported in this statement context", 5);
				else execute_statement(statement);
				if (ast_join_pending) {
					ast_join_pending = false;
					frame.index--;
					active_ast_coroutine = previous_active;
					return;
				}
				coroutine.replaying_calls = false;
				coroutine.call_record.clear();
				coroutine.call_replay_cursor = 0;
				if (jump_target >= 0 && coroutine.frames.size() == 1) {
					coroutine.frames.write[0].index = jump_target + 1;
					jump_target = -1;
				}
			}
			continue;
		}
		Statement *control = frame.control;
		if (control->type == STMT_TRY) {
			auto *s = static_cast<TryStatement *>(control);
			if (frame.phase == 0) {
				ast_try_frames.push_back(s);
				ast_try_phases.push_back(0);
				frame.phase = 1; sync_try_depth(); push_body(s->try_block); continue;
			}
			if (frame.phase == 1 && !vg_goto_pending() && error_state.has_error && error_state.mode == ErrorState::NONE) {
				if (!s->catch_var_name.is_empty()) {
					Dictionary exception = vg_make_exception(error_state.message, error_state.code);
					variables[s->catch_var_name] = exception;
				}
				error_state.has_error = false;
				if (!ast_try_phases.is_empty()) ast_try_phases.write[ast_try_phases.size() - 1] = 1;
				frame.phase = 2;
				sync_try_depth();
				push_body(s->catch_block);
				continue;
			}
			if (frame.phase < 3) {
				frame.saved_error = error_state;
				frame.saved_suppress = goto_suppress_serial;
				goto_suppress_serial = goto_serial;
				error_state.has_error = false; error_state.mode = ErrorState::NONE;
				if (!ast_try_phases.is_empty()) ast_try_phases.write[ast_try_phases.size() - 1] = 2;
				frame.phase = 3; sync_try_depth(); push_body(s->finally_block); continue;
			}
			goto_suppress_serial = frame.saved_suppress;
			if (!ast_try_frames.is_empty() && ast_try_frames[ast_try_frames.size() - 1] == s) {
				ast_try_frames.remove_at(ast_try_frames.size() - 1);
				ast_try_phases.remove_at(ast_try_phases.size() - 1);
			}
			if (!error_state.has_error && error_state.mode == ErrorState::NONE) error_state = frame.saved_error;
			coroutine.frames.remove_at(top);
			continue;
		}
		if (control->type == STMT_WITH) {
			auto *s = static_cast<WithStatement *>(control);
			if (frame.phase == 0) {
				Variant context = evaluate_expression(s->expression);
				if (!error_state.has_error) {
					with_stack.push_back(context); frame.phase = 1; push_body(s->body); continue;
				}
			} else if (!with_stack.is_empty()) with_stack.remove_at(with_stack.size() - 1);
			coroutine.frames.remove_at(top); continue;
		}
		ErrorState::Mode exit_mode = ErrorState::EXIT_FOR, continue_mode = ErrorState::CONTINUE_FOR;
		if (control->type == STMT_WHILE) { exit_mode = ErrorState::EXIT_WHILE; continue_mode = ErrorState::CONTINUE_WHILE; }
		if (control->type == STMT_DO) { exit_mode = ErrorState::EXIT_DO; continue_mode = ErrorState::CONTINUE_DO; }
		if (error_state.has_error) {
			if (error_state.mode == exit_mode) {
				error_state.has_error = false; error_state.mode = ErrorState::NONE;
				coroutine.frames.remove_at(top); continue;
			}
			if (error_state.mode == continue_mode) {
				error_state.has_error = false; error_state.mode = ErrorState::NONE;
			} else { coroutine.frames.remove_at(top); continue; }
		}
		if (++frame.iterations > 10000000) {
			raise_error("Await loop iteration limit exceeded", 5);
			coroutine.frames.remove_at(top); continue;
		}
		if (control->type == STMT_FOR) {
			auto *s = static_cast<ForStatement *>(control);
			if (frame.phase == 0) {
				Variant start = evaluate_expression(s->from_val);
				frame.limit = evaluate_expression(s->to_val);
				frame.step = s->step_val ? evaluate_expression(s->step_val) : Variant(1);
				if (ast_join_pending) {
					ast_join_pending = false;
					active_ast_coroutine = previous_active;
					return;
				}
				assign_variable(s->variable_name, start); frame.phase = 1;
			} else {
				Variant result; bool valid = false;
				Variant::evaluate(Variant::OP_ADD, variables[s->variable_name], frame.step, result, valid);
				if (valid) assign_variable(s->variable_name, result);
				else raise_error("Invalid For increment in Await continuation", 13);
			}
			double value = variables[s->variable_name], step = frame.step, limit = frame.limit;
			if (!error_state.has_error && (step >= 0 ? value <= limit : value >= limit)) { push_body(s->body); continue; }
		} else if (control->type == STMT_FOR_EACH) {
			auto *s = static_cast<ForEachStatement *>(control);
			if (frame.phase == 0) {
				Variant collection = evaluate_expression(s->collection);
				if (collection.get_type() == Variant::OBJECT) {
					VGCollection *vg_coll = Object::cast_to<VGCollection>((Object *)collection);
					if (vg_coll) collection = vg_coll->to_array();
				}
				if (collection.get_type() == Variant::ARRAY || Variant::can_convert(collection.get_type(), Variant::ARRAY)) frame.items = collection;
				else if (collection.get_type() == Variant::DICTIONARY) frame.items = Dictionary(collection).keys();
				else if (collection.get_type() == Variant::STRING) {
					String text = collection;
					for (int i = 0; i < text.length(); i++) frame.items.push_back(String::chr(text[i]));
				} else if (collection.get_type() != Variant::NIL) { // Nothing iterates zero times (VM parity)
					raise_error("For Each requires an Array, Dictionary, or String", 13);
				}
				frame.phase = 1;
			}
			if (!error_state.has_error && frame.index < frame.items.size()) {
				assign_variable(s->variable_name, frame.items[frame.index]);
				if (!s->index_variable_name.is_empty()) assign_variable(s->index_variable_name, frame.index);
				frame.index++; push_body(s->body); continue;
			}
		} else if (control->type == STMT_WHILE) {
			auto *s = static_cast<WhileStatement *>(control);
			bool condition = evaluate_expression(s->condition).booleanize();
			if (ast_join_pending) {
				ast_join_pending = false;
				active_ast_coroutine = previous_active;
				return;
			}
			if (!error_state.has_error && condition) { push_body(s->body); continue; }
		} else if (control->type == STMT_DO) {
			auto *s = static_cast<DoStatement *>(control);
			bool enter = true;
			if (s->condition_type != DoStatement::NONE && (!s->is_post_condition || frame.phase != 0)) {
				bool condition = evaluate_expression(s->condition).booleanize();
				if (ast_join_pending) {
					ast_join_pending = false;
					active_ast_coroutine = previous_active;
					return;
				}
				enter = s->condition_type == DoStatement::WHILE ? condition : !condition;
			}
			frame.phase = 1;
			if (!error_state.has_error && enter) { push_body(s->body); continue; }
		}
		coroutine.frames.remove_at(top);
	}
	active_ast_coroutine = previous_active;
}

bool VisualGasicInstance::ast_coroutine_still_suspended(int64_t id) const {
	for (int i = 0; i < ast_coroutines.size(); i++) {
		if (ast_coroutines[i].id == id) return true;
	}
	return false;
}

Variant VisualGasicInstance::ast_function_result(SubDefinition *function) const {
	if (!function || function->type != SubDefinition::TYPE_FUNCTION) {
		return Variant();
	}
	if (variables.has(function->name)) {
		return variables[function->name];
	}
	return Variant();
}

bool VisualGasicInstance::try_replay_ast_call(Variant &r_ret, bool &r_found) {
	if (!active_ast_coroutine || !active_ast_coroutine->replaying_calls) {
		return false;
	}
	if (active_ast_coroutine->call_replay_cursor >= active_ast_coroutine->call_record.size()) {
		return false;
	}
	const AstCallRecord &record = active_ast_coroutine->call_record[active_ast_coroutine->call_replay_cursor++];
	r_ret = record.result;
	r_found = record.found;
	return true;
}

void VisualGasicInstance::record_ast_call(const Variant &p_ret, bool p_found) {
	if (!active_ast_coroutine || active_ast_coroutine->replaying_calls) {
		return;
	}
	AstCallRecord record;
	record.result = p_ret;
	record.found = p_found;
	active_ast_coroutine->call_record.push_back(record);
}

bool VisualGasicInstance::suspend_ast_for_join(AstCoroutine &coroutine, int64_t target_id) {
	coroutine.locals.clear();
	for (const String &name : coroutine.local_names) {
		if (variables.has(name)) coroutine.locals[name] = variables[name];
	}
	coroutine.contexts = with_stack;
	coroutine.error = error_state;
	coroutine.join_target_id = target_id;
	ast_coroutines.push_back(coroutine);
	register_await_join(target_id, coroutine.id, true);
	return true;
}

void VisualGasicInstance::register_await_join(int64_t target_id, int64_t waiter_id, bool waiter_is_ast) {
	if (await_completed_results.has(target_id)) {
		Variant result = await_completed_results[target_id];
		if (waiter_is_ast) {
			for (int i = 0; i < ast_coroutines.size(); i++) {
				if (ast_coroutines[i].id == waiter_id) {
					ast_coroutines.write[i].join_target_id = target_id;
					break;
				}
			}
			resume_ast_coroutine(waiter_id);
		} else {
			for (int i = 0; i < coroutine_stack.size(); i++) {
				if (coroutine_stack[i].id == waiter_id) {
					coroutine_stack.write[i].join_ready = true;
					coroutine_stack.write[i].join_result = result;
					break;
				}
			}
			_resume_coroutine(waiter_id);
		}
		return;
	}
	AwaitJoinWaiter waiter;
	waiter.waiter_id = waiter_id;
	waiter.waiter_is_ast = waiter_is_ast;
	await_join_waiters[target_id].push_back(waiter);
}

Variant VisualGasicInstance::wrap_external_async_result(const Variant &p_ret) {
	const int64_t id = pending_await_join_id;
	if (id == 0) {
		return p_ret;
	}
	pending_await_join_id = 0;
	if (await_completed_results.has(id)) {
		return await_completed_results[id];
	}
	Ref<VGScriptFunctionState> state;
	state.instantiate();
	gdscript_await_states[id] = state;
	return Signal(state.ptr(), "completed");
}

void VisualGasicInstance::complete_await_coroutine(int64_t id, const Variant &result) {
	if (id == 0) return;
	await_completed_results[id] = result;
	if (gdscript_await_states.has(id)) {
		Ref<VGScriptFunctionState> state = gdscript_await_states[id];
		gdscript_await_states.erase(id);
		if (state.is_valid()) {
			state->finish(result);
		}
	}
	if (!await_join_waiters.has(id)) {
		return;
	}
	Vector<AwaitJoinWaiter> waiters = await_join_waiters[id];
	await_join_waiters.erase(id);
	for (int i = 0; i < waiters.size(); i++) {
		const AwaitJoinWaiter &waiter = waiters[i];
		if (waiter.waiter_is_ast) {
			resume_ast_coroutine(waiter.waiter_id);
		} else {
			for (int c = 0; c < coroutine_stack.size(); c++) {
				if (coroutine_stack[c].id == waiter.waiter_id) {
					coroutine_stack.write[c].join_ready = true;
					coroutine_stack.write[c].join_result = result;
					break;
				}
			}
			_resume_coroutine(waiter.waiter_id);
		}
	}
}
