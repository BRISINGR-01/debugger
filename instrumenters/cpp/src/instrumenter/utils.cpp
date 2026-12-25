#include <clang/AST/ParentMapContext.h>
#include <fstream>
#include <mutex>
#include <string>

#include "Ctx.hpp"
#include "utils.hpp"

const std::string escape(std::string s)
{
    std::string out;
    out.reserve(s.size());
    for (char c : s)
    {
        if (c == '"' || c == '\\')
            out += '\\';
        out += c;
    }
    return out;
}

const std::string sanitizeStr(std::string s)
{
    for (auto &c : s)
        if (!isalnum((unsigned char)c) && c != '_')
            c = '_';
    return s;
}

// Get the source text of an expression (may be empty on failure).
std::string exprText(const Expr *e)
{
    if (!e)
        return {};
    CharSourceRange r = CharSourceRange::getTokenRange(e->getSourceRange());
    bool invalid = false;
    StringRef s = Lexer::getSourceText(r, *Ctx::SM, *Ctx::LO, &invalid);
    if (invalid)
        return {};
    return s.str();
}

std::optional<Loc> getLoc(SourceLocation start, SourceLocation end)
{
    if (start.isInvalid() || end.isInvalid() ||
        Ctx::SM->isInSystemHeader(start) || Ctx::SM->isInSystemHeader(end))
        return {};

    PresumedLoc p_start = Ctx::SM->getPresumedLoc(start);
    if (p_start.isInvalid())
        return {};
    PresumedLoc p_end = Ctx::SM->getPresumedLoc(end);
    if (p_end.isInvalid())
        return {};

    return Loc{
        .start = {.line = p_start.getLine(), .col = p_start.getColumn()},
        .end = {.line = p_end.getLine(), .col = p_end.getColumn()},
    };
}

bool shouldSkipFn(const std::string &funcName)
{
    if (funcName.starts_with("__dbg"))
        return true;

    return false;
}

std::string getLambdaVariableName(CXXMethodDecl *FD)
{
    auto Parents = Ctx::CTX->getParents(*FD);

    while (!Parents.empty())
    {
        const clang::DynTypedNode &Parent = Parents[0];

        if (const auto *VD = Parent.get<VarDecl>())
            return VD->getNameAsString();

        if (const auto *FD2 = Parent.get<FunctionDecl>())
            break;

        auto Next = Ctx::CTX->getParents(Parent);
        if (Next.empty())
            break;

        Parents = Next;
    }

    return {};
}

std::string read_file(std::filesystem::path path)
{
    constexpr auto read_size = std::size_t{4096};
    auto stream = std::ifstream{path};
    stream.exceptions(std::ios_base::badbit);

    if (!stream.is_open())
    {
        std::cerr << "Error opening \"" << path << '"' << std::endl;
        exit(1);
    }

    auto out = std::string{};
    auto buf = std::string(read_size, '\0');
    while (stream.read(&buf[0], read_size))
    {
        out.append(buf, 0, stream.gcount());
    }
    out.append(buf, 0, stream.gcount());
    return out;
}
