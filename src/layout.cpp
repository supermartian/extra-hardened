#include "extra.h"
#include <clang/Basic/SourceManager.h>
#include <clang/Lex/Lexer.h>
#include <clang/Lex/PPCallbacks.h>
#include <clang/Lex/Preprocessor.h>
#include <llvm/ADT/StringExtras.h>

using namespace clang;
namespace lint {
namespace {
using Skipped = std::vector<std::pair<unsigned, unsigned>>;

unsigned advanceColumn(unsigned col, StringRef line) {
    for (unsigned char c : line) {
        if (c == '\t')
            col += 8 - (col % 8);
        else if ((c & 0xc0) != 0x80)
            ++col;
    }
    return col;
}

// Inspect token gaps only. Raw strings, escaped literals and comment bodies
// remain opaque, and a header is lexed with its translation unit's language.
void checkLayout(Reporter r, const LangOptions &lang, FileID file, const Skipped &skipped) {
    auto buffer = r.sm.getBufferOrNone(file);
    if (!buffer)
        return;
    auto code = buffer->getBuffer();
    auto start = r.sm.getLocForStartOfFile(file);
    Lexer lexer(file, *buffer, r.sm, lang);
    lexer.SetCommentRetentionState(true);
    bool cpp = r.cpp();
    auto skip = skipped.begin();
    unsigned prevEnd = 0, lineStart = 0, column = 0;
    StringRef prev;
    bool directive = false, ignoreWidth = false, prevComment = false;
    for (;;) {
        Token tok;
        lexer.LexFromRawLexer(tok);
        bool eof = tok.is(tok::eof);
        unsigned pos = eof ? code.size() : r.sm.getFileOffset(tok.getLocation());
        unsigned end = eof ? pos : pos + tok.getLength();
        while (skip != skipped.end() && pos > skip->second)
            ++skip;
        if (skip != skipped.end() && pos >= skip->first && !eof) {
            prevEnd = end;
            prev = {};
            continue;
        }
        auto gap = code.slice(prevEnd, pos);
        bool newline = false;
        for (unsigned j = prevEnd; j < pos; ++j) {
            if (code[j] != '\n' && code[j] != '\r')
                continue;
            if (j > prevEnd && (code[j - 1] == ' ' || code[j - 1] == '\t') && !prev.empty())
                r.report(start.getLocWithOffset(j - 1),
                         cpp ? "mysql-trailing-space" : "linux-trailing-space");
            lineStart = j + 1;
            newline = true;
        }
        if (eof) {
            if (!gap.empty() && (gap.back() == ' ' || gap.back() == '\t') && !prev.empty())
                r.report(start.getLocWithOffset(pos - 1),
                         cpp ? "mysql-trailing-space" : "linux-trailing-space");
            break;
        }

        auto loc = tok.getLocation();
        auto text = code.slice(pos, end);
        if (newline || prev.empty()) {
            directive = tok.is(tok::hash) || (directive && gap.contains('\\'));
            ignoreWidth = false;
            column = 0;
            auto indent = code.slice(lineStart, pos);
            if (!cpp && !directive && !tok.is(tok::comment) && indent.starts_with(" ") &&
                (prev.empty() || prev == "{" || prev == "}" || prev == ";" || prev == ":"))
                r.report(loc, "linux-indent");
        }
        column = advanceColumn(column, newline ? code.slice(lineStart, pos) : gap);
        column = advanceColumn(column, text);
        if (cpp && gap.contains('\t'))
            r.report(loc, "mysql-tabs");
        if (!directive && !tok.is(tok::comment)) {
            // An initializer's '=' is punctuation rather than an AST BinaryOperator.
            if (tok.is(tok::equal) && prev != "operator" && end < code.size() &&
                (gap.empty() || !llvm::isSpace(code[end])))
                r.report(loc, cpp ? "mysql-operator-space" : "linux-operator-space");
            if (!newline && tok.is(tok::l_paren)) {
                if (gap.empty() && (prev == "if" || prev == "while" || prev == "for" || prev == "switch" ||
                                    (cpp && prev == "catch")))
                    r.report(loc, cpp ? "mysql-control-space" : "linux-control-space");
                if (!gap.empty() && prev == "sizeof")
                    r.report(loc, cpp ? "mysql-sizeof-space" : "linux-sizeof-space");
            }
            if (!prevComment && !newline && !gap.empty() && (prev == "(" || tok.is(tok::r_paren)))
                r.report(loc, cpp ? "mysql-paren-space" : "linux-paren-space");

            if (tok.isLiteral() && text.contains('"'))
                ignoreWidth = true;
            if (!ignoreWidth && column > 80) {
                r.report(loc, cpp ? "mysql-line-length" : "linux-line-length");
                ignoreWidth = true;
            }
        }
        prevComment = tok.is(tok::comment);
        if (tok.isLiteral() || prevComment) {
            auto last = text.rfind('\n');
            if (last != StringRef::npos) {
                lineStart = pos + last + 1;
                column = advanceColumn(0, text.drop_front(last + 1));
            }
        }
        prevEnd = end;
        prev = text;
    }
}

class LayoutCallbacks final : public PPCallbacks {
    Reporter r;
    const LangOptions &lang;
    std::map<FileID, Skipped> files;

  public:
    LayoutCallbacks(Reporter r, const LangOptions &lang) : r(r), lang(lang) {
        files.try_emplace(r.sm.getMainFileID());
    }
    void LexedFileChanged(FileID id, LexedFileChangeReason reason, SrcMgr::CharacteristicKind type, FileID,
                          SourceLocation) override {
        if (reason == LexedFileChangeReason::EnterFile && type == SrcMgr::C_User &&
            r.sm.getFileEntryRefForID(id))
            files.try_emplace(id);
    }
    void SourceRangeSkipped(SourceRange range, SourceLocation) override {
        auto [file, begin] = r.sm.getDecomposedLoc(range.getBegin());
        auto [endFile, end] = r.sm.getDecomposedLoc(range.getEnd());
        if (auto it = files.find(file); it != files.end() && file == endFile)
            it->second.emplace_back(begin, end);
    }
    void EndOfMainFile() override {
        for (const auto &[file, skipped] : files)
            checkLayout(r, lang, file, skipped);
    }
};
} // namespace

void installLayout(Reporter r, Preprocessor &pp) {
    pp.addPPCallbacks(std::make_unique<LayoutCallbacks>(r, pp.getLangOpts()));
}
} // namespace lint
