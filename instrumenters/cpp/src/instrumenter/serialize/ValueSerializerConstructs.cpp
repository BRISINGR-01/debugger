#include "./ValueSerializer.hpp"
#include "./json.hpp"
#include "utils.hpp"

void ValueSerializer::constructStructPrinter(RecordDecl *RD, Rewriter &RW)
{
  const DeclContext *DC = RD->getDeclContext();
  if (DC->isFunctionOrMethod())
    return;

  const RecordDecl *Outer = RD;
  while (const auto *P = dyn_cast<RecordDecl>(Outer->getDeclContext()))
    Outer = P;

  const auto printer = recordPrinter(RD);
  if (findPrinter(printer.fn))
    return;

  SourceLocation end = Outer->getEndLoc(); // the closing '}'
  if (end.isInvalid() || end.isMacroID())
    return; // can't rewrite reliably

  // step past the ';' (or a declarator: `struct {..} foo;`)
  SourceLocation after = Lexer::findLocationAfterToken(
      end, tok::semi, Ctx.getSourceManager(), Ctx.getLangOpts(),
      /*SkipTrailingWhitespaceAndNewLine=*/true);
  if (after.isInvalid())
    return;

  // Nested types need qualification relative to the insertion scope:
  // after the outer record we are in the outer's enclosing namespace, so
  // "Outer::Inner" is correct; for top-level records it is just the name.
  std::string typeRef = RD->getName().str();
  for (const auto *P = dyn_cast<RecordDecl>(RD->getDeclContext()); P;
       P = dyn_cast<RecordDecl>(P->getDeclContext()))
    typeRef = P->getName().str() + "::" + typeRef;

  const bool isCXX = Ctx.getLangOpts().CPlusPlus;
  std::string param = isCXX ? "const " + typeRef + " &v"
                            : "const " + typeRef + " *pv"; // C: no refs
  std::string self = isCXX ? "v." : "pv->";

  jsonStr json;
  for (const FieldDecl *FD : RD->fields())
  {
    if (FD->getIdentifier() == nullptr)
      continue; // anonymous struct/union member
    std::string fname = FD->getNameAsString();
    std::string access = self + fname;
    if (FD->isBitField())
      access = "(long long)(" + access + ")";
    json.addKeyVal(fname, serialize(access, FD->getType()));
  }

  std::ostringstream fnDecl;
  fnDecl << "inline std::string " << printer.fn << "(" << param;

  if (auto *CTSD = dyn_cast<ClassTemplateSpecializationDecl>(RD))
  {
    unsigned typeArgCount = printer.extraPrinters;
    for (const TemplateArgument &arg : CTSD->getTemplateArgs().asArray())
      if (arg.getKind() == TemplateArgument::Type)
      {
        if (typeArgCount-- <= 0)
          break;

        fnDecl << ", __dbg_printer_t " << arg.getAsDecl()->getNameAsString();
      }
  }

  fnDecl << ")";

  RW.InsertTextAfter(after, '\n' + fnDecl.str() + "\n{\n  return " + json.str() + ";\n}\n");

  // insert friend statement to acces private fields
  if (Ctx.getLangOpts().CPlusPlus)
  {
    RW.InsertTextBefore(end, "friend " + fnDecl.str() + ";\n");
  }
}

const std::optional<std::string> ValueSerializer::constructEnumPrinter(EnumDecl *ED, Rewriter &RW)
{
  // enums in uninstantiated templates or function-local scopes: skip
  // (can't define a free function inside a function; dependent names aren't writable)
  const DeclContext *DC = ED->getDeclContext();
  if (DC->isFunctionOrMethod() || DC->isDependentContext())
    return {};

  // --- names ---
  std::string typeRef, keySource;
  if (ED->getIdentifier())
  {
    typeRef = ED->getName().str();
    keySource = ED->getQualifiedNameAsString();
  }
  else if (const TypedefNameDecl *TD = ED->getTypedefNameForAnonDecl())
  {
    typeRef = TD->getName().str();
    keySource = TD->getQualifiedNameAsString();
  }
  else
    return {};

  // --- dedupe / register ---
  const std::string printer = dbgPrefix + sanitizeStr(keySource);
  if (findPrinter(printer))
    return printer;

  // Enclosing records: qualify relative to the insertion scope, which is
  // the scope containing the OUTERMOST record (or the enum itself if top-level).
  const RecordDecl *Outer = nullptr;
  for (const DeclContext *P = ED->getDeclContext(); P; P = P->getParent())
    if (const auto *R = dyn_cast<RecordDecl>(P))
      Outer = R; // keeps walking up; ends at outermost

  std::string qualifier; // "Outer::Mid::"
  for (const DeclContext *P = ED->getDeclContext(); P; P = P->getParent())
    if (const auto *R = dyn_cast<RecordDecl>(P))
      qualifier = R->getName().str() + "::" + qualifier;
  if (!Outer && !ED->getIdentifier())
    qualifier.clear();
  std::string fullRef = qualifier + typeRef;

  // --- insertion point ---
  const Decl *anchor = Outer ? static_cast<const Decl *>(Outer)
                             : static_cast<const Decl *>(ED);
  SourceLocation end = anchor->getEndLoc();
  if (end.isInvalid() || end.isMacroID())
    return {};
  SourceLocation after = Lexer::findLocationAfterToken(
      end, tok::semi, Ctx.getSourceManager(), Ctx.getLangOpts(), true);
  if (after.isInvalid())
    return {};

  // --- body ---
  const bool isCXX = Ctx.getLangOpts().CPlusPlus;
  // Reference form is valid for both scoped and unscoped enums in C++11+;
  // C has no `::`, and enumerators live in the enclosing scope.
  // Enumerators of a C++ enum nested in a class are qualified by the class,
  // not the enum, for unscoped enums, so both spellings are covered by
  // qualifying with the enum name (valid since C++11).
  std::ostringstream fn;
  fn << "\ninline std::string " << printer << "(" << fullRef << " v)\n{\n"
     << "  switch (v)\n    {\n";

  for (const EnumConstantDecl *EC : ED->enumerators())
  {
    std::string n = EC->getNameAsString();
    std::string label = isCXX ? (fullRef + "::" + n) : n;
    fn << "  case " << label << ": return \"\\\"" << label << "\\\"\";\n";
  }

  fn << "  default: return __dbg_unsupported();\n    }\n}\n";

  RW.InsertTextAfter(after, fn.str());
  printerFns.emplace_back(0, printer);
  return printer;
}

const std::string ValueSerializer::constructArraySerializer(const ArrayType *AT, const std::string &expr)
{
  QualType elemT = AT->getElementType();

  // char[N] is a string; char[N][M] recurses below as an array of strings
  if (elemT.getCanonicalType().getUnqualifiedType()->isCharType())
    return dbgPrefix + "cstr(" + expr + ")";

  const auto *CAT = dyn_cast<ConstantArrayType>(AT);
  if (!CAT)
  {
    if (!isa<VariableArrayType>(AT))
      return unsupported(clang::QualType(AT, 0));

    static unsigned tmpId = 0;
    const std::string id = std::to_string(tmpId++);
    const std::string n = "__dbg_n" + id;
    const std::string sh = "__dbg_s" + id;
    const std::string i = "__dbg_i" + id;
    const std::string out = "__dbg_o" + id;
    const std::string cap = std::to_string(kMaxUnrolled);

    return "({ size_t " + n + " = sizeof(" + expr + ") / sizeof((" + expr + ")[0]); size_t " +
           sh + " = " + n + " < " + cap + " ? " + n + " : " + cap + "; std::string " +
           out + " = \"[\"; for (size_t " + i + " = 0; " + i + " < " + sh + "; ++" + i + ") { if (" +
           i + ") " + out + " += \", \"; " + out + " += " +
           serialize("(" + expr + ")[" + i + "]", elemT) + "; }  if (" +
           n + " > " + sh + ") " + out + " += (" + sh + " ? \", ...\" : \"...\"); " +
           out + " += \"]\"; " + out + "; })";
  }

  uint64_t size = CAT->getSize().getZExtValue();
  uint64_t shown = std::min(size, kMaxUnrolled);

  std::stringstream call;
  call << dbgPrefix << "arr(" + std::to_string(size) << ", " << std::to_string(shown);

  for (uint64_t i = 0; i < shown; ++i)
    call << ", " + serialize("(" + expr + ")[" + std::to_string(i) + "]", elemT);
  call << ")";

  return call.str();
}

const std::string ValueSerializer::unsupported(const QualType T)
{
  return "\"\\\"<" + typeToStr(T) + ">\\\"\"";
}
