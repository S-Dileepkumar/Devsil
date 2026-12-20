// T-007 diagnostic: Dump IR from Slang adapter for always_comb_block specimen
#include "../src/runtime/engine.h"
#include "../src/frontend/adapter.h"
#include "../src/core/ir.h"
#include <iostream>
#include <iomanip>

using devsil::frontend::create_adapter;
using devsil::ir::Expr;
using devsil::ir::Stmt;
using devsil::ir::IRModule;
using devsil::ir::ExprKind;
using devsil::ir::StmtKind;

void print_expr(const Expr* expr, int indent = 0) {
    if (!expr) {
        std::cout << std::string(indent, ' ') << "nullptr\n";
        return;
    }
    std::string pad(indent, ' ');
    std::cout << pad << "Expr:\n";
    std::cout << pad << "  kind: " << static_cast<int>(expr->kind) << "\n";
    std::cout << pad << "  width: " << expr->width << "\n";
    if (expr->kind == ExprKind::Const) {
        std::cout << pad << "  const_val: " << expr->const_val << "\n";
    } else if (expr->kind == ExprKind::VarRef) {
        std::cout << pad << "  name: " << expr->name << "\n";
    } else if (expr->kind == ExprKind::Unary) {
        std::cout << pad << "  op: '" << expr->op << "'\n";
    } else if (expr->kind == ExprKind::Binary) {
        std::cout << pad << "  op: '" << expr->op << "' (int=" << (int)expr->op << ")\n";
    }
    std::cout << pad << "  lhs:\n";
    print_expr(expr->lhs.get(), indent + 4);
    std::cout << pad << "  rhs:\n";
    print_expr(expr->rhs.get(), indent + 4);
}

void print_stmt(const Stmt* stmt, int indent = 0) {
    if (!stmt) {
        std::cout << std::string(indent, ' ') << "nullptr\n";
        return;
    }
    std::string pad(indent, ' ');
    std::cout << pad << "Stmt:\n";
    std::cout << pad << "  kind: " << static_cast<int>(stmt->kind) << "\n";
    if (stmt->kind == StmtKind::Assign || stmt->kind == StmtKind::NBA) {
        std::cout << pad << "  target: " << stmt->target << "\n";
        std::cout << pad << "  value:\n";
        print_expr(stmt->value.get(), indent + 4);
    } else if (stmt->kind == StmtKind::If) {
        std::cout << pad << "  cond:\n";
        print_expr(stmt->cond.get(), indent + 4);
        std::cout << pad << "  then_stmt:\n";
        print_stmt(stmt->then_stmt.get(), indent + 4);
        std::cout << pad << "  else_stmt:\n";
        print_stmt(stmt->else_stmt.get(), indent + 4);
    } else if (stmt->kind == StmtKind::Block) {
        for (const auto& sub : stmt->sub) {
            print_stmt(sub.get(), indent + 4);
        }
    }
}

void print_module(const IRModule& mod, int indent = 0) {
    std::string pad(indent, ' ');
    std::cout << "Module: " << mod.name << "\n";
    std::cout << "  Ports:\n";
    for (const auto& port : mod.ports) {
        std::cout << "  " << port.name << " [" << port.width << "]\n";
    }
    std::cout << "  Signals:\n";
    for (const auto& sig : mod.signals) {
        std::cout << "  " << sig.name << " [" << sig.width << "]\n";
    }
    std::cout << "  Procedural blocks:\n";
    for (const auto& pb : mod.procedural_blocks) {
        std::cout << pad << "  body (" << static_cast<int>(pb.type) << "):\n";
        std::cout << pad << "    body_ir: " << pb.body_ir << "\n";
        std::cout << pad << "    statements (" << pb.body.size() << "):\n";
        for (const auto& stmt : pb.body) {
            print_stmt(stmt.get(), indent + 8);
        }
    }
}

int main(int argc, char* argv[]) {
    auto adapter = create_adapter();
    if (!adapter) {
        std::cerr << "Failed to create adapter\n";
        return 1;
    }

    std::string sv_path = "tests/specimens/always_comb_block.sv";
    auto unit = adapter->parse({sv_path});

    if (!unit.diagnostics.empty()) {
        std::cerr << "Diagnostics:\n";
        for (const auto& diag : unit.diagnostics) {
            std::cerr << "  " << static_cast<int>(diag.severity) << ": " << diag.message << "\n";
        }
    }

    if (!unit.top_module_name.empty() && unit.modules.count(unit.top_module_name)) {
        print_module(unit.modules.at(unit.top_module_name));
    } else if (!unit.modules.empty()) {
        for (const auto& [name, mod] : unit.modules) {
            print_module(mod);
        }
    }

    return 0;
}