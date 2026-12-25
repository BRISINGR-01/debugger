#include "construct_calls.hpp"
#include "Ctx.hpp"

void addCtx(std::ostringstream &os, const std::string &kind, const Loc &loc)
{
    os << "__dbg_fmt_ctx(__dbg_ctx_id, \"" << kind << "\","
       << loc.start.line << "," << loc.start.col << ","
       << loc.end.line << "," << loc.end.col << ")";
}

int construct_args(std::ostringstream &os, clang::FunctionDecl *FD)
{
    int args_count = 0;
    for (const ParmVarDecl *P : FD->parameters())
    {
        if (!P->getName().empty())
            args_count++;
    }

    os << "struct __dbg_Var __dbg_args[" << args_count << +"] = {";

    for (const ParmVarDecl *P : FD->parameters())
    {
        if (P->getName().empty())
            continue;
        std::string name = P->getNameAsString();
        const QualType type = P->getType();

        auto loc = getLoc(P->getBeginLoc(), Lexer::getLocForEndOfToken(P->getEndLoc(), 0, *Ctx::SM, *Ctx::LO));
        if (!loc.has_value())
            continue;

        os << "{\""
           << escape(name) << "\",\""
           << escape(Ctx::serializer->typeToStr(type)) << "\","
           << Ctx::serializer->serialize(name, type) << ","
           << std::to_string(loc->start.line) << ","
           << std::to_string(loc->start.col) << ","
           << std::to_string(loc->end.line) << ","
           << std::to_string(loc->end.col)
           << "},";
    }

    os << "};\n";

    return args_count;
}

std::string construct_func_enter_ev(const std::string &file, Loc &loc, const std::string &func, clang::FunctionDecl *FD)
{
    std::ostringstream os;
    int args_count = construct_args(os, FD);
    os << "std::string __dbg_ctx_id = __dbg_gen_id(\"" << escape(file) << "\", " << loc.start.line << ");\n"
       << "__func_enter(";
    addCtx(os, "enter", loc);
    os << ", \"" << escape(func) << "\", __dbg_args, " << args_count << ");\n";
    return os.str();
}

std::string construct_func_return_ev(Loc &loc, ReturnStmt *RS)
{
    Expr *retVal = RS->getRetValue();
    if (!retVal)
        return construct_func_exit_ev(loc);
    std::string rtext = exprText(retVal);
    if (rtext.empty())
        return construct_func_exit_ev(loc);

    std::string tname = Ctx::serializer->typeToStr(retVal->getType());
    std::ostringstream os;

    os << "__func_return(";
    addCtx(os, "exit", loc);
    os << ",\"" << escape(tname) << "\"," << Ctx::serializer->serialize(rtext, retVal->getType()) << ");\n";
    return os.str();
}

std::string construct_func_exit_ev(Loc &loc)
{
    std::ostringstream os;
    os << "__func_exit(";
    addCtx(os, "exit", loc);
    os << ");\n";

    return os.str();
}

std::string construct_var_decl_ev(const Loc &loc, VarDecl *VD)
{
    const std::string name = VD->getNameAsString();
    const QualType type = VD->getType();

    std::ostringstream os;
    os << "__var_decl(";
    addCtx(os, "declare", loc);
    os << ", \"" << name << "\", \"" << Ctx::serializer->typeToStr(type) << "\", " << Ctx::serializer->serialize(name, type) << ");\n";

    return os.str();
}

std::string construct_var_decl(Var var)
{
    return Ctx::serializer->typeToStr(var.type, false) + " " + var.name + ";\n";
}

std::string construct_var_assign(Var var, const std::string expr)
{
    return Ctx::serializer->typeToStr(var.type, false) + " " + var.name + " = " + expr + ";\n";
}

std::string construct_expr_ev(Var var)
{
    std::ostringstream os;
    os << "__expr(";
    addCtx(os, "expr", var.loc);
    os << ", \"" << Ctx::serializer->typeToStr(var.type) << "\", " << Ctx::serializer->serialize(var.name, var.type) << ")";

    return os.str();
}

std::string construct_loop_iter(const Loc &loc, std::vector<Var> vars)
{
    std::ostringstream os;
    os << "static int __dbg_iter = 0;\nstruct __dbg_Var __dbg_loop_vars[" << vars.size() << +"] = {";

    for (const Var &var : vars)
    {
        os << "{\""
           << escape(var.name) << "\",\""
           << escape(Ctx::serializer->typeToStr(var.type)) << "\","
           << Ctx::serializer->serialize(var.name, var.type) << ","
           << var.loc.start.line << ","
           << var.loc.start.col << ","
           << var.loc.end.line << ","
           << var.loc.end.col
           << "},";
    }

    os << "};\n__loop_iter(";
    addCtx(os, "loop_iter", loc);
    os << ", __dbg_iter++, __dbg_loop_vars," << vars.size() << ");";

    return os.str();
}

std::string construct_assign_ev(Var var, const std::string oldVarName, const std::string tmpVarName)
{
    std::ostringstream os;
    os << "__var_change(";
    addCtx(os, "change", var.loc);
    os << ", \"" << var.name << "\", \"" << Ctx::serializer->typeToStr(var.type) << "\", " << Ctx::serializer->serialize(tmpVarName, var.type) << ", " << Ctx::serializer->serialize(oldVarName, var.type) << ")";

    return os.str();
}
