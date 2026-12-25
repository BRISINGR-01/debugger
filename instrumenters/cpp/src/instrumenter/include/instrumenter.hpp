#pragma once
#include "clang/AST/ASTConsumer.h"
#include "clang/AST/ParentMapContext.h"
#include "clang/AST/RecordLayout.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/Basic/FileManager.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Frontend/CompilerInstance.h"
#include "clang/Frontend/FrontendPluginRegistry.h"
#include "clang/Lex/Lexer.h"
#include "clang/Rewrite/Core/Rewriter.h"
#include "llvm/Support/raw_ostream.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "./construct_calls.hpp"
#include "./schema.hpp"
#include "./utils.hpp"
#include "Ctx.hpp"
#include "serialize/ValueSerializer.hpp"

class InstrumentVisitor : public RecursiveASTVisitor<InstrumentVisitor>
{
public:
    // ── Functions ─────────────────────────────────────────────────────────────
    bool VisitFunctionDecl(FunctionDecl *FD);
    bool VisitLambdaExpr(LambdaExpr *LE);

    bool VisitDeclStmt(DeclStmt *DS);
    bool TraverseCompoundStmt(CompoundStmt *CS);
    bool TraverseUnaryOperator(UnaryOperator *UO);
    bool TraverseIfStmt(IfStmt *IS);
    bool TraverseBinaryOperator(BinaryOperator *BO);

    bool TraverseForStmt(ForStmt *S);
    bool VisitWhileStmt(WhileStmt *S);
    bool VisitDoStmt(DoStmt *S);
    bool VisitCXXForRangeStmt(CXXForRangeStmt *S);
    bool VisitRecordDecl(clang::RecordDecl *D);
    bool VisitEnumDecl(clang::EnumDecl *ED);

private:
    std::vector<std::vector<std::string>> pendingStmts;
    int tempCounter_ = 0;
    std::set<unsigned> declDone; // guards against double visits (e.g. template instantiations)

    std::string genVarName() { return "__ev" + std::to_string(tempCounter_++); }

    void pushBoundary() { pendingStmts.emplace_back(); }

    // flush accumulated hoisted lines by inserting them right before `loc`
    void flushBoundary(SourceLocation loc)
    {
        std::string all;
        for (auto &s : pendingStmts.back())
            all += s;
        if (!all.empty())
            Ctx::RW->InsertTextBefore(loc, all);
        pendingStmts.pop_back();
    }

    struct PendingAssign
    {
        BinaryOperator *bo;
        std::string funcName, varName, typeName, file;
        int line;
    };
    std::vector<PendingAssign> pendingAssignments_;

    // Walk all ReturnStmts inside a FunctionDecl body and insert recorder call.
    // We do a recursive walk manually since the visitor top-level call
    // might descend into nested lambdas. We only want returns at this
    // function level.
    void walkForReturns(Stmt *S, FunctionDecl *FD, const std::string &fname);
    void instrumentReturn(ReturnStmt *RS, FunctionDecl *FD, const std::string &fname);
    // Ensure a statement body is wrapped in braces (for braceless if/loop bodies).
    void ensureBraces(Stmt *body);
    void instrumentLoopBody(Stmt *body, std::string instrumentation);

    bool hasError(const Stmt *S) const;
};

class InstrumenterConsumer : public ASTConsumer
{
public:
    std::filesystem::path outputDir;
    std::filesystem::path srcRoot;

    explicit InstrumenterConsumer(CompilerInstance &CI);
    void HandleTranslationUnit(ASTContext &Ctx) override;

private:
    CompilerInstance &CI;
    Rewriter RW;
    ValueSerializer serializer;
    std::string dbgHeader;
};
