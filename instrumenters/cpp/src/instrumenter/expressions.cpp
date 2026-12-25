#include "./include/instrumenter.hpp"

// ── Variable declarations ─────────────────────────────────────────────────
bool InstrumentVisitor::VisitDeclStmt(DeclStmt *DS)
{
    // Ignore loop variables
    auto parents = Ctx::CTX->getParents(*DS);
    if (!parents.empty())
    {
        if (const ForStmt *FS = parents[0].get<ForStmt>(); FS && FS->getInit() == DS)
            return true;

        if (const auto *RFS = parents[0].get<CXXForRangeStmt>();
            RFS &&
            RFS->getLoopVariable() &&
            DS->isSingleDecl() &&
            DS->getSingleDecl() == RFS->getLoopVariable())
            return true;
    }

    SourceLocation insertLoc = Lexer::getLocForEndOfToken(DS->getEndLoc(), 0, *Ctx::SM, *Ctx::LO);

    if (insertLoc.isInvalid())
        return true;

    for (auto *D : DS->decls())
    {
        auto *VD = dyn_cast<VarDecl>(D);
        if (!VD || VD->isImplicit() || VD->getName().empty() || VD->hasGlobalStorage())
            continue;

        auto loc = getLoc(VD->getBeginLoc(), VD->getEndLoc());
        if (!loc)
            continue;

        Ctx::RW->InsertTextBefore(insertLoc, construct_var_decl_ev(*loc, VD));
    }

    return true;
}

// --- statement-level boundary: every statement directly inside a
// CompoundStmt gets its own hoisting point right before it.
bool InstrumentVisitor::TraverseCompoundStmt(CompoundStmt *CS)
{
    for (Stmt *child : CS->body())
    {
        pushBoundary();
        TraverseStmt(child);
        flushBoundary(child->getBeginLoc());
    }
    return true; // children already handled manually, don't descend again
}

// --- if/for/while conditions need the same treatment, but hoisted
// before the WHOLE enclosing statement, not inside the condition.
bool InstrumentVisitor::TraverseIfStmt(IfStmt *IS)
{
    pushBoundary();
    if (Expr *cond = IS->getCond())
        TraverseStmt(cond);
    flushBoundary(IS->getBeginLoc());

    if (Stmt *then = IS->getThen())
    {
        ensureBraces(then);
        TraverseStmt(then);
    }

    if (Stmt *els = IS->getElse())
    {
        TraverseStmt(els);
        // Wrap the else-branch UNLESS it's itself another `if`
        // (that's a normal else-if chain and each `if` gets visited on its own).
        if (!isa<IfStmt>(els))
            ensureBraces(els);
    }
    return true;
}

// ForStmt/WhileStmt/DoStmt/SwitchStmt/ReturnStmt follow the identical
// pattern: pushBoundary() -> traverse the expr part(s) -> flush before
// the enclosing stmt's begin loc -> then traverse the non-expr parts
// (body, etc.) normally.

// --- post-order handling of binary operators ---
bool InstrumentVisitor::TraverseBinaryOperator(BinaryOperator *BO)
{
    if (hasError(BO))
        return RecursiveASTVisitor::TraverseBinaryOperator(BO);

    // 1. children first (deepest subexpressions get hoisted/replaced
    //    before we build our own text)
    TraverseStmt(BO->getLHS());
    TraverseStmt(BO->getRHS());

    if (BO->getType()->isVoidType() || BO->getOpcode() == BO_Comma) // In C++ the comma operator can yield an lvalue, and copying it into a temp would break that.
        return true;                                                // can't hold a void value in a temp

    std::optional<Loc> loc = getLoc(BO->getBeginLoc(), BO->getEndLoc());
    if (!loc)
        return true;

    // 2. now query the REWRITTEN text -- includes children's temp
    //    names already substituted in, e.g. "4 * __ev0" not "4 * (9+a)"
    CharSourceRange fullRange = CharSourceRange::getTokenRange(BO->getSourceRange());
    std::string origText = Ctx::RW->getRewrittenText(fullRange);

    const QualType type = BO->getType();

    PrintingPolicy PP(*Ctx::LO);

    auto hoistDecl = [&](const std::string &name)
    {
        pendingStmts.back().push_back(
            type.getUnqualifiedType().getCanonicalType().getAsString(PP) + " " + name + ";\n");
    };

    // helper: DeclRefExpr, or member chain rooted at a DeclRefExpr (s.a.b, p->a); no calls/subscripts
    auto isSimpleLhs = [](const Expr *E)
    {
        E = E->IgnoreParenImpCasts();
        while (auto *M = dyn_cast<MemberExpr>(E))
            E = M->getBase()->IgnoreParenImpCasts();
        return isa<DeclRefExpr>(E);
    };

    // hoist "T name;" -- QualType::print puts the name in the right place, so
    // function-pointer and pointer-to-array types are spelled correctly too
    auto hoistNamed = [&](QualType t, const std::string &placeholder)
    {
        std::string s;
        llvm::raw_string_ostream ss(s);
        t.getUnqualifiedType().getCanonicalType().print(ss, PP, placeholder);
        pendingStmts.back().push_back(ss.str() + ";\n");
    };

    std::ostringstream ss;

    if (BO->isAssignmentOp())
    {
        Expr *LHS = BO->getLHS()->IgnoreParenImpCasts();

        if (LHS->refersToBitField() || LHS->getType().isVolatileQualified())
        {
            ss << origText;
        }
        else if (isSimpleLhs(LHS))
        {
            // "c = 4 * __evN"  ->
            // (old = c, c = 4 * __evN, __assign(..., old, c), c)
            std::string expr = exprText(LHS);

            std::string old = genVarName();
            hoistDecl(old);
            ss << '(' << old << " = " << expr << ", "
               << origText << ", "
               << construct_assign_ev({expr, type, *loc}, old, expr) << ", "
               << expr << ')';
        }
        else if (LHS->isLValue())
        {
            // arr[i++] = 9  ->  (p = &(arr[i++]), old = *p, *p = (9), __assign(..., old, *p), *p)
            std::string p = genVarName();
            std::string old = genVarName();
            hoistNamed(type, old);
            hoistNamed(LHS->getType(), "*" + p);

            std::string lhsTxt = Ctx::RW->getRewrittenText(
                CharSourceRange::getTokenRange(LHS->getSourceRange()));
            std::string rhsTxt = Ctx::RW->getRewrittenText(
                CharSourceRange::getTokenRange(BO->getRHS()->getSourceRange()));
            std::string deref = "*" + p;

            ss << '(' << p << " = &(" << lhsTxt << "), "
               << old << " = " << deref << ", "
               << deref << ' ' << BO->getOpcodeStr().str() << " (" << rhsTxt << "), "
               << construct_assign_ev({deref, type, *loc}, old, deref) << ", "
               << deref << ')';
        }
        else
        {
            // ...?
        }
    }
    else
    { // expressions
        // 4 * c -> (val = 4 * c, __expr(..., val), val)
        std::string val = genVarName();
        hoistDecl(val);
        ss << '(' << val << " = " << origText << ", "
           << construct_expr_ev({val, type, *loc}) << ", "
           << val << ')';
    }

    // replace the node in place; nothing but declarations is hoisted
    Ctx::RW->ReplaceText(fullRange, ss.str());
    return true;
}

bool InstrumentVisitor::TraverseUnaryOperator(UnaryOperator *UO)
{
    if (!UO->isIncrementDecrementOp())
        return RecursiveASTVisitor::TraverseUnaryOperator(UO);

    TraverseStmt(UO->getSubExpr());

    std::optional<Loc> loc = getLoc(UO->getBeginLoc(), UO->getEndLoc());
    if (!loc.has_value())
        return true;

    CharSourceRange fullRange = CharSourceRange::getTokenRange(UO->getSourceRange());
    std::string originalText = Lexer::getSourceText(fullRange, *Ctx::SM, *Ctx::LO).str();

    const QualType type = UO->getType();
    const bool post = UO->isPostfix();
    Expr *Sub = UO->getSubExpr()->IgnoreParenImpCasts();
    PrintingPolicy PP(*Ctx::LO);

    auto hoistNamed = [&](QualType t, const std::string &placeholder)
    {
        std::string s;
        llvm::raw_string_ostream ss(s);
        t.getUnqualifiedType().getCanonicalType().print(ss, PP, placeholder);
        pendingStmts.back().push_back(ss.str() + ";\n");
    };

    std::string oldVal = genVarName();
    std::ostringstream ss;

    auto isSimpleLhs = [](const Expr *E)
    {
        E = E->IgnoreParenImpCasts();
        while (auto *M = dyn_cast<MemberExpr>(E))
            E = M->getBase()->IgnoreParenImpCasts();
        return isa<DeclRefExpr>(E);
    };

    if (isSimpleLhs(Sub) && !Sub->getType().isVolatileQualified())
    {
        std::string name = exprText(Sub);
        hoistNamed(type, oldVal);

        // ++i  ->  (old = i, ++i, __assign(.., old, i), i)
        ss << '(' << oldVal << " = " << name << ", "
           << originalText << ", "
           << construct_assign_ev({name, type, *loc}, oldVal, name) << ", "
           << name << ')';
    }
    else if (Sub->isLValue() && !Sub->refersToBitField() &&
             !Sub->getType().isVolatileQualified())
    {
        // arr[i++]++, (*f())--, ...: take the address once, operate through the pointer
        std::string p = genVarName();
        std::string deref = "*" + p;
        std::string op = UnaryOperator::getOpcodeStr(UO->getOpcode()).str(); // "++" / "--"
        std::string subTxt = Ctx::RW->getRewrittenText(
            CharSourceRange::getTokenRange(Sub->getSourceRange()));

        hoistNamed(type, oldVal);
        hoistNamed(Sub->getType(), deref); // prints "T *pN"

        ss << '(' << p << " = &(" << subTxt << "), ";
        if (post)
            ss << oldVal << " = (" << deref << ")" << op << ", ";
        else
            ss << oldVal << " = " << deref << ", " << op << "(" << deref << "), ";
        ss << construct_assign_ev({deref, type, *loc}, oldVal, deref) << ", "
           << (post ? oldVal : deref) << ')';
    }
    else
    {
        // volatile / bitfield: log the resulting value only
        if (!post && UO->isLValue()) // C++ ++x is an lvalue; a temp copy would break it
            return true;

        hoistNamed(type, oldVal);
        ss << '(' << oldVal << " = (" << originalText << "), "
           << construct_expr_ev({oldVal, type, *loc}) << ", "
           << oldVal << ')';
    }

    Ctx::RW->ReplaceText(fullRange, ss.str());
    return true;
}

bool InstrumentVisitor::hasError(const Stmt *S) const
{
    if (!S)
        return false;

    bool found = false;

    class ErrorVisitor : public RecursiveASTVisitor<ErrorVisitor>
    {
    public:
        bool &found;

        explicit ErrorVisitor(bool &found) : found(found) {}

        bool VisitExpr(Expr *E)
        {
            if (E->containsErrors())
            {
                found = true;
                return false;
            }
            return true;
        }
    };

    ErrorVisitor V(found);
    V.TraverseStmt(const_cast<Stmt *>(S));

    return found;
}