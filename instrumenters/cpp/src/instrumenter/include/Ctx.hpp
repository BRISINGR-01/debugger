#pragma once

#include <clang/AST/ASTContext.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Rewrite/Core/Rewriter.h>

#include "serialize/ValueSerializer.hpp"

class Ctx
{
public:
    static void SetUp(ASTContext *CTX, Rewriter *RW, ValueSerializer *serializer);

    static inline Rewriter *RW = nullptr;
    static inline ASTContext *CTX = nullptr;
    static inline SourceManager *SM = nullptr;
    static inline ValueSerializer *serializer = nullptr;
    static inline const LangOptions *LO = nullptr;
};