#pragma once

#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/PrettyPrinter.h"
#include "clang/AST/Type.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Rewrite/Core/Rewriter.h"
#include <functional>
#include <set>
#include <string>

using namespace clang;

#define MAX_DEPTH 4

struct Printer
{
    const unsigned extraPrinters;
    const std::string fn;
};

class ValueSerializer
{
private:
    const ASTContext &Ctx;
    Rewriter &RW;
    static constexpr uint64_t kMaxUnrolled = 16; // cap generated code size

    bool isStd(const RecordType *RT);
    const std::string constructArraySerializer(const ArrayType *AT, const std::string &expr);
    const std::string unsupported(const QualType T);

    std::vector<Printer> printerFns;
    const Printer recordPrinter(const RecordDecl *RD);

public:
    std::set<std::string> customPrinterSignatures{};
    std::set<std::string> customPrinterFnImpls{};
    std::string dbgPrefix = "__dbg_";
    ValueSerializer(const ASTContext &Ctx, Rewriter &RW);

    /// Type as string that can be instrumented as code
    const std::string typeToStr(QualType QT, bool pretty = true);

    const std::optional<Printer> findPrinter(const std::string &objectName);

    const Printer getPrinter(QualType type);
    /// If the passed function is a printer (ex: __dbg_<fn name>) -> register it
    void registerIfPrinter(const FunctionDecl *FD);

    void constructStructPrinter(RecordDecl *RD, Rewriter &RW);
    const std::optional<std::string> constructEnumPrinter(EnumDecl *ED, Rewriter &RW);
    // const std::string constructUnionPrinter(UnionDecl *ED, Rewriter &RW);

    const std::string serialize(const std::string expr, QualType type);
};
