#pragma once

#include "clang/AST/ASTConsumer.h"
#include "clang/Basic/FileManager.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Frontend/CompilerInstance.h"
#include "clang/Frontend/FrontendPluginRegistry.h"
#include "clang/Lex/Lexer.h"
#include "clang/Rewrite/Core/Rewriter.h"
#include "llvm/Support/raw_ostream.h"

#include <filesystem>
#include <iostream>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "./utils.hpp"

using namespace clang;

struct Loc
{
    struct
    {
        u_int line;
        u_int col;
    } start;
    struct
    {
        u_int line;
        u_int col;
    } end;
};

enum class DebugType
{
    Number = 0,
    String,
    Void,
    Object,
    Unknown
};

const std::string escape(std::string s);
const std::string sanitizeStr(std::string s);

// Get the source text of an expression (may be empty on failure).
std::string exprText(const Expr *e);
std::optional<Loc> getLoc(SourceLocation start, SourceLocation end);
bool shouldSkipFn(const std::string &funcName);
std::string getLambdaVariableName(CXXMethodDecl *FD);
std::string read_file(std::filesystem::path path);