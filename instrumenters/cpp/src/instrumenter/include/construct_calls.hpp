#pragma once
#include <sstream>

#include "serialize/ValueSerializer.hpp"
#include "utils.hpp"

struct Var
{
    std::string name;
    QualType type;
    Loc loc;
};

std::string construct_func_enter_ev(const std::string &file, Loc &loc, const std::string &func, clang::FunctionDecl *FD);
std::string construct_func_return_ev(Loc &loc, ReturnStmt *RS);
std::string construct_func_exit_ev(Loc &loc);

std::string construct_var_decl(Var var);
std::string construct_var_assign(Var var, const std::string expr);

std::string construct_assign_ev(Var var, const std::string oldVarName, const std::string tmpVarName);
std::string construct_var_decl_ev(const Loc &loc, VarDecl *VD);
std::string construct_expr_ev(Var var);

std::string construct_loop_iter(const Loc &loc, std::vector<Var> vars);
