#include "instrumenter.hpp"
#include "Ctx.hpp"

InstrumenterConsumer::InstrumenterConsumer(CompilerInstance &CI)
    : CI(CI), RW(CI.getSourceManager(), CI.getLangOpts()), serializer(ValueSerializer(CI.getASTContext(), RW))
{
    const std::filesystem::path header = std::filesystem::path(__FILE__).parent_path().parent_path() / "recorder" / "recorder.hpp";
    dbgHeader = read_file(header);
}

void InstrumenterConsumer::HandleTranslationUnit(ASTContext &Ctx)
{
    Ctx::SetUp(&Ctx, &RW, &serializer);
    InstrumentVisitor visitor;

    visitor.TraverseDecl(Ctx.getTranslationUnitDecl());

    // Filter Rewriter output
    for (auto I = RW.buffer_begin(), E = RW.buffer_end(); I != E; ++I)
    {
        const FileEntry *FE = Ctx::SM->getFileEntryForID(I->first);
        if (!FE)
            continue;

        std::filesystem::path file = FE->tryGetRealPathName().str();

        // Skip writing files that are outside the workspace
        if (!file.string().starts_with(srcRoot.string()) || file.filename().string() == "__dbg_emit")
            continue;

        const std::filesystem::path out = outputDir / std::filesystem::relative(file, srcRoot);

        std::error_code EC;
        llvm::raw_fd_ostream os(out.c_str(), EC, llvm::sys::fs::OF_Text);
        if (EC)
        {
            llvm::errs() << "Cannot write \"" << out << "\": " << EC.message() << "\n";
            continue;
        }

        os << dbgHeader << '\n';
        I->second.write(os);

        llvm::outs() << "[instrumenter] wrote: " << out << "\n";
    }
}
