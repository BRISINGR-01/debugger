#include "Ctx.hpp"

void Ctx::SetUp(ASTContext *CTX, Rewriter *RW, ValueSerializer *serializer)
{
    Ctx::RW = RW;
    Ctx::CTX = CTX;
    Ctx::SM = &CTX->getSourceManager();
    Ctx::serializer = serializer;
    Ctx::LO = &CTX->getLangOpts();
}