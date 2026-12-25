#include "./include/instrumenter.hpp"

void InstrumentVisitor::instrumentLoopBody(Stmt *body, std::string instrumentation)
{
    if (!body)
        return;

    // Already has braces.
    if (auto *CS = dyn_cast<CompoundStmt>(body))
    {
        Ctx::RW->InsertTextAfterToken(CS->getLBracLoc(), instrumentation);
        return;
    }

    // No braces: insert opening brace + instrumentation.
    SourceLocation begin = body->getBeginLoc();
    SourceLocation end = Lexer::getLocForEndOfToken(
        body->getEndLoc(), 0, *Ctx::SM, *Ctx::LO);

    if (begin.isInvalid() || end.isInvalid())
        return;

    Ctx::RW->InsertTextBefore(begin, "{\n" + instrumentation);
    Ctx::RW->InsertTextAfter(end, "\n}");
}

bool InstrumentVisitor::VisitWhileStmt(WhileStmt *S)
{
    ensureBraces(S->getBody());
    return true;
}

bool InstrumentVisitor::VisitDoStmt(DoStmt *S)
{
    ensureBraces(S->getBody());
    return true;
}

bool InstrumentVisitor::TraverseForStmt(ForStmt *S)
{
    const auto loopLoc = getLoc(S->getBeginLoc(), S->getEndLoc());
    if (!loopLoc)
        return true;

    std::vector<Var> vars;
    if (const auto *DS = dyn_cast_or_null<DeclStmt>(S->getInit()))
    {
        for (const auto *D : DS->decls())
        {
            const auto *VD = dyn_cast<VarDecl>(D);
            if (!VD || VD->isImplicit() || VD->getName().empty())
                continue;

            const auto loc = getLoc(VD->getBeginLoc(), VD->getEndLoc());
            if (!loc)
                continue;

            vars.emplace_back(VD->getNameAsString(), VD->getType(), std::move(*loc));
        }
    }

    instrumentLoopBody(S->getBody(), construct_loop_iter(*loopLoc, std::move(vars)));

    // skip the Init and Inc - they are handled in __loop_iter
    if (S->getBody())
        TraverseStmt(S->getBody());
    if (S->getCond())
        TraverseStmt(S->getCond());

    return true;
}

bool InstrumentVisitor::VisitCXXForRangeStmt(CXXForRangeStmt *S)
{
    VarDecl *VD = S->getLoopVariable();
    if (!VD || VD->isImplicit())
        return true;

    auto loc = getLoc(S->getBeginLoc(), S->getEndLoc());
    if (!loc)
        return true;

    std::vector<Var> vars;
    if (auto *DD = dyn_cast<DecompositionDecl>(VD)) // ex: for (auto &[idx, val] : {...})
    {
        for (auto *Binding : DD->bindings())
        {
            if (const auto varLoc = getLoc(Binding->getBeginLoc(), Binding->getEndLoc()))
            {
                vars.push_back({Binding->getNameAsString(), Binding->getBinding()->getType(), *varLoc});
            }
        }
    }
    else
    {
        const auto varLoc = getLoc(VD->getBeginLoc(), VD->getEndLoc());
        if (!varLoc)
            return true;

        vars.push_back({VD->getNameAsString(), VD->getType(), *varLoc});
    }

    instrumentLoopBody(S->getBody(), construct_loop_iter(*loc, vars));

    return true;
}

bool InstrumentVisitor::VisitRecordDecl(clang::RecordDecl *RD)
{
    // Only inspect definitions of structs/classes
    if (!RD->isCompleteDefinition() || RD->isImplicit() || !RD->getDefinition() || RD->getNameAsString().starts_with("_"))
        return true;

    if (RD->getIdentifier() == nullptr && !RD->getTypedefNameForAnonDecl())
        return true;

    // 2. Handle C++ specific template constraints
    if (auto *CXXRD = clang::dyn_cast<clang::CXXRecordDecl>(RD))
    {
        // Skip template definitions that aren't concrete instantiations
        if (CXXRD->isDependentType() ||
            CXXRD->getDescribedClassTemplate() != nullptr)
            return true;
    }

    // Skip standard library internal structs if you don't want them
    SourceLocation Loc = RD->getLocation();
    if (Ctx::SM->isInSystemHeader(Loc) || Ctx::SM->isInSystemHeader(Ctx::SM->getSpellingLoc(Loc)))
        return true;

    // if (isa<ClassTemplateSpecializationDecl>(RD))
    //     return true; // skip all instantiations/specializations of class templates

    Ctx::serializer->constructStructPrinter(RD, *Ctx::RW);

    return true;
}

bool InstrumentVisitor::VisitEnumDecl(clang::EnumDecl *ED)
{
    // Skip enums nested in uninstantiated templates: getQualifiedNameAsString()
    // may embed unresolved template parameter text there, which isn't valid
    // as a standalone type reference.
    if (ED->isTemplated() || ED->getDeclContext()->isDependentContext())
        return true;

    // Skip standard library internal structs if you don't want them
    SourceLocation Loc = ED->getLocation();
    if (Ctx::SM->isInSystemHeader(Loc) || Ctx::SM->isInSystemHeader(Ctx::SM->getSpellingLoc(Loc)))
        return true;

    Ctx::serializer->constructEnumPrinter(ED, *Ctx::RW);

    return true;
}

// Ensure a statement body is wrapped in braces (for braceless if/loop bodies).
void InstrumentVisitor::ensureBraces(Stmt *body)
{
    if (!body || isa<CompoundStmt>(body))
        return;

    SourceLocation end = Ctx::SM->getExpansionLoc(body->getEndLoc());

    // Move end to just past the last token of the statement (handles the
    // trailing ';' for expression/decl statements correctly).
    end = Lexer::getLocForEndOfToken(end, 0, *Ctx::SM, *Ctx::LO);
    if (end.isInvalid())
        return;

    Ctx::RW->InsertTextBefore(body->getBeginLoc(), "{ ");
    Ctx::RW->InsertTextAfterToken(end, " }");
}
