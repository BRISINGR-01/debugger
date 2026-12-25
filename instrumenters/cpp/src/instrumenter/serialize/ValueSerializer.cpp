
#include "iostream"

#include "./ValueSerializer.hpp"
#include "./json.hpp"
#include "utils.hpp"

ValueSerializer::ValueSerializer(const ASTContext &Ctx, Rewriter &RW) : Ctx(Ctx), RW(RW)
{
  printerFns.emplace_back(0, "__dbg_bool");
  printerFns.emplace_back(0, "__dbg_char");
  printerFns.emplace_back(0, "__dbg_short");
  printerFns.emplace_back(0, "__dbg_int");
  printerFns.emplace_back(0, "__dbg_long");
  printerFns.emplace_back(0, "__dbg_long_long");
  printerFns.emplace_back(0, "__dbg_float");
  printerFns.emplace_back(0, "__dbg_double");
  printerFns.emplace_back(0, "__dbg_long_double");
  printerFns.emplace_back(0, "__dbg_cstr");
  printerFns.emplace_back(0, "__dbg_null");
  printerFns.emplace_back(0, "__dbg_unsupported");

  if (Ctx.getLangOpts().CPlusPlus)
  {
    printerFns.emplace_back(0, "__dbg_basic_string");
    printerFns.emplace_back(1, "__dbg_arr");
    printerFns.emplace_back(1, "__dbg_vector");
    printerFns.emplace_back(2, "__dbg_map");
    printerFns.emplace_back(0, "__dbg_addr");
  }
}

bool ValueSerializer::isStd(const RecordType *RT)
{
  const RecordDecl *RD = RT->getDecl();
  if (const auto *NS = dyn_cast<NamespaceDecl>(RD->getDeclContext()))
    return NS->getName() == "std";

  return false;
}

/// Policy used when the printed type has to compile: keeps `struct`/`union`/
/// `enum` keywords in C, drops them in C++.
PrintingPolicy codePolicy(const ASTContext &Ctx)
{
  bool isCPP = Ctx.getLangOpts().CPlusPlus;
  PrintingPolicy PP = Ctx.getPrintingPolicy();
  PP.SuppressTagKeyword = isCPP;
  // PP.AnonymousTagLocations = false;
  PP.PrintAsCanonical = true;
  PP.Bool = !isCPP;
  return PP;
}

// Not neccesserary existent! For template specializations
// (this covers std::vector, std::map, std::string==basic_string<char>,
// and any third-party or user template) we key off the TEMPLATE NAME,
// not the full instantiation — so vector<int> and vector<Foo> both
// resolve to "_dbg_vector".
const Printer ValueSerializer::recordPrinter(const RecordDecl *RD)
{
  if (auto *CTSD = dyn_cast<ClassTemplateSpecializationDecl>(RD))
  {
    std::string name = dbgPrefix + sanitizeStr(
                                       CTSD->getSpecializedTemplate()->getNameAsString());

    const auto printer = findPrinter(name);
    if (printer)
      return *printer;

    unsigned typeArgCount = 0;
    for (const TemplateArgument &arg : CTSD->getTemplateArgs().asArray())
      if (arg.getKind() == TemplateArgument::Type)
        ++typeArgCount;

    return Printer{typeArgCount, name};
  }

  if (RD->getIdentifier() == nullptr)
  {
    if (const TypedefNameDecl *TD = RD->getTypedefNameForAnonDecl())
      return Printer{0, dbgPrefix + sanitizeStr(TD->getQualifiedNameAsString())};

    // fully anonymous, no typedef -> fall back to a stable-ish
    // per-decl key; won't be human readable but avoids collisions
    return Printer{
        0,
        dbgPrefix + sanitizeStr(RD->getQualifiedNameAsString() +
                                std::to_string(reinterpret_cast<uintptr_t>(RD))),
    };
  }

  // plain struct/class (user or third-party, non-template):
  // qualify to avoid collisions between e.g. ns1::Foo and ns2::Foo
  return Printer{0, dbgPrefix + sanitizeStr(RD->getQualifiedNameAsString())};
}

const std::string ValueSerializer::typeToStr(QualType QT, bool pretty)
{
  if (QT.isNull())
    return "null";

  if (!pretty)
    QT = QT.getCanonicalType();

  QT = QT.getNonReferenceType();
  QT = QT.getUnqualifiedType();

  if (QT.isNull())
    return "null";

  if (QT->isBooleanType())
  {
    if (pretty)
      return "bool";
    return Ctx.getLangOpts().CPlusPlus ? "bool" : "_Bool";
  }

  return QT.getAsString();
}

const std::optional<Printer> ValueSerializer::findPrinter(const std::string &printer)
{
  const auto printerName = sanitizeStr(printer);
  for (const auto &p : printerFns)
  {
    if (p.fn == printerName)
      return p;
  }

  return {};
}

const Printer ValueSerializer::getPrinter(QualType type)
{
  type = type.getCanonicalType().getUnqualifiedType();

  if (type->isReferenceType())
    return getPrinter(type->getPointeeType());

  if (type->isPointerType() || type->getAsArrayTypeUnsafe())
    return {0, "unsupported"}; // handled structurally in serialize(), not a simple name lookup

  if (const BuiltinType *BT = type->getAs<BuiltinType>())
  {
    switch (BT->getKind())
    {
    case BuiltinType::Void:
      return {0, dbgPrefix + "void"};
    case BuiltinType::Bool:
      return {0, dbgPrefix + "bool"};
    case BuiltinType::Char8:
    case BuiltinType::Char_S:
    case BuiltinType::Char_U:
    case BuiltinType::SChar:
    case BuiltinType::UChar:
      return {0, dbgPrefix + "char"};
    case BuiltinType::WChar_S:
    case BuiltinType::WChar_U:
    case BuiltinType::Short:
    case BuiltinType::UShort:
    case BuiltinType::ShortFract:
    case BuiltinType::UShortFract:
    case BuiltinType::ShortAccum:
    case BuiltinType::UShortAccum:
      return {0, dbgPrefix + "short"};
    case BuiltinType::Char16:
    case BuiltinType::Char32:
    case BuiltinType::Int:
    case BuiltinType::UInt:
    case BuiltinType::Fract:
    case BuiltinType::UFract:
    case BuiltinType::Accum:
    case BuiltinType::UAccum:
      return {0, dbgPrefix + "int"};
    case BuiltinType::Long:
    case BuiltinType::ULong:
    case BuiltinType::LongAccum:
    case BuiltinType::ULongAccum:
      return {0, dbgPrefix + "long"};
    case BuiltinType::LongLong:
    case BuiltinType::ULongLong:
    case BuiltinType::Int128:  // might not fit
    case BuiltinType::UInt128: // might not fit
    case BuiltinType::BitInt:  // might not fit
      return {0, dbgPrefix + "long_long"};
    case BuiltinType::Float:
    case BuiltinType::Half:
    case BuiltinType::Float16:
    case BuiltinType::BFloat16:
    case BuiltinType::LongFract:
    case BuiltinType::ULongFract:
      return {0, dbgPrefix + "float"};
    case BuiltinType::Double:
      return {0, dbgPrefix + "double"};
    case BuiltinType::Float128:
    case BuiltinType::LongDouble:
      return {0, dbgPrefix + "long_double"};
    case BuiltinType::NullPtr:
      return {0, dbgPrefix + "null"};
      // // Other Clang-specific builtin types
      // case BuiltinType::ObjCId:
      //   return {0, dbgPrefix + "objc_id"};

      // case BuiltinType::ObjCClass:
      //   return {0, dbgPrefix + "objc_class"};

      // case BuiltinType::ObjCSel:
      //   return {0, dbgPrefix + "objc_sel"};
    default:
      return {0, dbgPrefix + "unsupported"};
    }
  }

  const Printer unsupported = {0, dbgPrefix + "unsupported"};

  if (const RecordDecl *RD = type->getAsRecordDecl())
    return findPrinter(recordPrinter(RD).fn)
        .value_or(unsupported);

  if (const EnumType *ET = type->getAs<EnumType>())
    return findPrinter(dbgPrefix + sanitizeStr(ET->getDecl()->getQualifiedNameAsString()))
        .value_or(unsupported);

  return unsupported;
}

void ValueSerializer::registerIfPrinter(const FunctionDecl *FD)
{
  if (!FD)
    return;

  std::string func = FD->getNameAsString();
  if (!FD->isInlineSpecified() || !func.starts_with(dbgPrefix) || FD->getNumParams() != 1)
    return;

  QualType retType = FD->getReturnType();
  if (retType.isNull())
    return;
  retType = retType.getNonReferenceType();
  if (retType.isNull())
    return;
  retType = retType.getUnqualifiedType();
  if (retType.isNull())
    return;
  retType = retType.getCanonicalType();
  if (retType.isNull())
    return;
  const RecordDecl *returnRD = retType->getAsRecordDecl();
  if (!returnRD || returnRD->getName() != "basic_string")
    return;

  const RecordType *paramRT = FD->getParamDecl(0)->getType()->getAs<RecordType>();
  if (!paramRT)
    return;

  // check if param type is correct
  const RecordDecl *paramRD = paramRT->getDecl();
  if (!paramRD || recordPrinter(paramRD).fn != func)
    return;

  printerFns.emplace_back(0, func);
}

const std::string ValueSerializer::serialize(const std::string expr, QualType T)
{
  if (T->isReferenceType())
    return serialize(expr, T->getPointeeType());

  if (const ArrayType *AT = T->getAsArrayTypeUnsafe())
    return constructArraySerializer(AT, expr);

  if (T->isPointerType())
  {
    QualType pointee = T->getPointeeType().getUnqualifiedType();
    if (pointee->isCharType() && !pointee->isSignedIntegerType())
      return dbgPrefix + "cstr(" + expr + ")";

    if (pointee->isFunctionType())
      return "\"" + escape(typeToStr(pointee)) + "\"";

    if (pointee->isVoidType())
      return dbgPrefix + "addr(" + expr + ")";

    return "(" + expr + " ? " + serialize("*(" + expr + ")", pointee) + " : \"null\")";
  }

  if (const EnumType *ET = T->getAs<EnumType>())
  {
    const std::string name = sanitizeStr(ET->getDecl()->getQualifiedNameAsString());
    if (const auto printer = findPrinter(dbgPrefix + name))
      return printer->fn + "(" + expr + ")";

    const EnumDecl *ED = ET->getDecl()->getDefinition();
    if (ED)
    {
      // builds + registers
      if (const auto printerName = constructEnumPrinter(const_cast<EnumDecl *>(ED), RW))
        return *printerName + "(" + expr + ")";
    }

    // no dedicated enum printer -> fall back to underlying integer type
    QualType underlying = ET->getDecl()->getIntegerType();
    if (underlying.isNull())
      return "\"" + name + ":<unresolved>\"";

    return serialize("static_cast<" + underlying.getAsString() + ">(" + expr + ")", underlying);
  }

  if (const RecordType *RT = T->getAs<RecordType>())
  {
    const RecordDecl *RD = RT->getDecl();
    const auto printer = findPrinter(recordPrinter(RD).fn);

    if (!printer)
      return unsupported(T);

    int extraPrinters = printer->extraPrinters;

    // Non-template record (plain struct/class) — printer takes only the value.
    const auto *CTSD = dyn_cast<ClassTemplateSpecializationDecl>(RD);
    if (!CTSD)
      return printer->fn + "(" + expr + ")";

    // C++ only: Template specialization — append one lambda per TYPE template argument.
    std::vector<QualType> types;

    for (const TemplateArgument &arg : CTSD->getTemplateArgs().asArray())
    {
      if (arg.getKind() != TemplateArgument::Type)
        continue; // skip non-type args (e.g. std::array<T, N>'s N)

      if (extraPrinters-- <= 0)
        break;

      types.push_back(arg.getAsType());
    }

    std::stringstream call;
    call << printer->fn;
    if (!types.empty())
    {
      call << '<';
      for (size_t i = 0; i < types.size(); i++)
      {
        call << typeToStr(types[i], false);
        if (i != types.size() - 1)
          call << ',';
      }
      call << '>';
    }
    call << "(" << expr;

    for (const QualType type : types)
    {
      call << ", [](const " << typeToStr(type, false)
           << " &el) { return " << serialize("el", type) << "; }";
    }
    call << ")";

    return call.str();
  }

  const auto printer = getPrinter(T);
  if (printer.extraPrinters == 0)
    return printer.fn + "(" + expr + ")";

  return unsupported(T);
}