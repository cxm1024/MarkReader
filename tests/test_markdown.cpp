// Keep test assertions active in Release builds.
#undef NDEBUG

#include "core/markdown_doc.h"
#include "core/sample_doc.h"
#include "core/syntax_hl.h"
#include "core/types.h"
#include "render/d2d_context.h"
#include "render/doc_layout.h"
#include "ui/app_update.h"
#include "ui/source_editor.h"

#include <windows.h>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>

using namespace mr;

static void TestMarkdownOutlineAndSlugs() {
    const std::string md = R"(
# Title One
## Sub Section
### Sub Section
## 中文标题 测试
)";
    auto doc = ParseMarkdownDocument(md, L"D:\\docs\\test.md");
    assert(doc.outline.size() == 4);
    assert(doc.outline[0].level == 1 && doc.outline[0].slug == "title-one");
    assert(doc.outline[1].level == 2 && doc.outline[1].slug == "sub-section");
    assert(doc.outline[2].level == 3 && doc.outline[2].slug == "sub-section-1");
    assert(doc.outline[3].level == 2 && doc.outline[3].title == L"中文标题 测试");
}

static void TestOutlineMathRanges() {
    const auto doc = ParseMarkdownDocument(R"(# Before $x^2$ and `$literal$` then \(\frac{1}{y}\) after
## Plain heading
)", L"outline.md");
    assert(doc.outline.size() == 2);
    const auto& entry = doc.outline[0];
    assert(entry.title == LR"(Before x^2 and $literal$ then \frac{1}{y} after)");
    assert(doc.doc_title == L"outline.md" && entry.title == doc.blocks[0].inline_content.plain_text);
    assert(entry.heading_id == doc.blocks[0].heading_id && entry.source_line == 0);
    assert(entry.slug == doc.blocks[0].slug);
    assert(entry.math_ranges.size() == 2);
    assert(entry.math_ranges[0].start == 7 && entry.math_ranges[0].length == 3);
    assert(entry.math_ranges[1].start == entry.title.find(L'\\'));
    assert(entry.title.substr(entry.math_ranges[1].start, entry.math_ranges[1].length) == LR"(\frac{1}{y})");
    assert(doc.outline[1].math_ranges.empty());
}

static void TestParagraphLineBreaks() {
    for (const std::string newline : {"\n", "\r\n"}) {
        const auto doc = ParseMarkdownDocument(
            "First line" + newline + "Second line" + newline + newline + "Next paragraph");
        assert(doc.blocks.size() == 2);
        assert(doc.blocks[0].kind == Block::Kind::Paragraph && doc.blocks[1].kind == Block::Kind::Paragraph);
        const auto& first = doc.blocks[0].inline_content;
        assert(first.plain_text == L"First line\nSecond line");
        assert(first.runs.size() == 3 && first.runs[1].kind == InlineRun::Kind::LineBreak);
        assert(doc.blocks[1].inline_content.plain_text == L"Next paragraph");
    }

    const auto heading = ParseMarkdownDocument("First line\nSecond line\n===\n");
    assert(heading.outline.size() == 1);
    assert(heading.outline[0].title == L"First line Second line");
    assert(heading.outline[0].slug == "first-line-second-line");
}

static void TestStrictListIndentation() {
    const auto doc = ParseMarkdownDocument(
        "- First item\n- Second item\n**Outside**\nNext line\n");
    assert(doc.blocks.size() == 2);
    assert(doc.blocks[0].kind == Block::Kind::List && doc.blocks[0].list_items.size() == 2);
    assert(doc.blocks[0].list_items[1].children[0].inline_content.plain_text == L"Second item");
    assert(doc.blocks[1].kind == Block::Kind::Paragraph);
    assert(doc.blocks[1].inline_content.plain_text == L"Outside\nNext line");

    const auto nested = ParseMarkdownDocument(
        "10. Parent\r\n\tTabbed continuation\r\n    - Child\r\n      Child continuation\r\n"
        "    Back in parent\r\n   Not indented enough\r\n");
    assert(nested.blocks.size() == 2);
    assert(nested.blocks[0].kind == Block::Kind::List && nested.blocks[0].list_start == 10);
    const auto& parent = nested.blocks[0].list_items[0].children;
    assert(parent.size() == 3);
    assert(parent[0].inline_content.plain_text == L"Parent\nTabbed continuation");
    assert(parent[1].kind == Block::Kind::List && parent[1].list_items.size() == 1);
    assert(parent[1].list_items[0].children[0].inline_content.plain_text == L"Child\nChild continuation");
    assert(parent[2].inline_content.plain_text == L"Back in parent");
    assert(nested.blocks[1].inline_content.plain_text == L"Not indented enough");

    const auto quoted = ParseMarkdownDocument(
        "> - Quoted item\n>   Continuation\n> Outside the list\nLazy quote continuation\n");
    assert(quoted.blocks.size() == 1 && quoted.blocks[0].kind == Block::Kind::BlockQuote);
    const auto& quote = quoted.blocks[0].children;
    assert(quote.size() == 2 && quote[0].kind == Block::Kind::List);
    assert(quote[0].list_items[0].children[0].inline_content.plain_text == L"Quoted item\nContinuation");
    assert(quote[1].inline_content.plain_text == L"Outside the list\nLazy quote continuation");
}

static void TestInlineAndDisplayMath() {
    const std::string md = R"(
Inline $E = mc^2$ and \(a^2 + b^2 = c^2\) inside text.

$$
\int_0^\infty e^{-x^2} dx = \frac{\sqrt{\pi}}{2}
$$

\[
A = \begin{pmatrix} 1 & 0 \\ 0 & 1 \end{pmatrix}
\]

```math
\sum_{n=1}^{\infty} \frac{1}{n^2} = \frac{\pi^2}{6}
```

```cpp
// Keep \(not math\) inside code block untouched
int x = 1;
```
)";
    auto doc = ParseMarkdownDocument(md);
    int inline_math = 0;
    int display_math = 0;
    int code_blocks = 0;
    for (const auto& b : doc.blocks) {
        if (b.kind == Block::Kind::Paragraph) {
            for (const auto& r : b.inline_content.runs) {
                if (r.kind == InlineRun::Kind::InlineMath) ++inline_math;
            }
        } else if (b.kind == Block::Kind::DisplayMath) {
            ++display_math;
        } else if (b.kind == Block::Kind::CodeBlock) {
            ++code_blocks;
            assert(b.code_text.find(L"\\(not math\\)") != std::wstring::npos);
        }
    }
    assert(inline_math == 2);
    assert(display_math == 3);
    assert(code_blocks == 1);

    // Adjacent inline math delimiters ($ touching CJK/ASCII without surrounding spaces)
    const std::string md_adj = R"(
第$k$个样本与$N=150$个点，压缩比144D$\to$60D且a$x$b紧邻，另外`$keep_code$`、\$escaped\$和 $5 and $10 不应变成公式。
)";
    auto doc_adj = ParseMarkdownDocument(md_adj);
    int adj_math = 0;
    bool saw_literal_money = false;
    for (const auto& b : doc_adj.blocks) {
        if (b.kind == Block::Kind::Paragraph) {
            for (const auto& r : b.inline_content.runs) {
                if (r.kind == InlineRun::Kind::InlineMath) ++adj_math;
                if (r.kind == InlineRun::Kind::Text && r.text.find(L"$5 and $10") != std::wstring::npos) {
                    saw_literal_money = true;
                }
            }
        }
    }
    assert(adj_math == 4);
    assert(saw_literal_money);
}

static void TestMarkdownPunctuationInsideMath() {
    const auto doc = ParseMarkdownDocument(
        R"(> *With probability $\frac{1}{2} - \frac{1}{e}$ in analysis, can we always find $p^*$?*（A. Yes / B. No） **答案：B. No**！
> **解析**：即使在 $E_1 \cap E_2$ 成立的概率下，也不能保证特定的 $p^*$。另一个点满足 $R < \|p^{**} - q\| \le cR$ 时，算法会直接返回 $p^{**}$。)" );
    assert(doc.blocks.size() == 1 && doc.blocks[0].kind == Block::Kind::BlockQuote);
    const auto& children = doc.blocks[0].children;
    assert(children.size() == 1 && children[0].kind == Block::Kind::Paragraph);

    std::vector<std::wstring> formulas;
    bool saw_bold_answer = false;
    for (const auto& run : children[0].inline_content.runs) {
        if (run.kind == InlineRun::Kind::InlineMath) formulas.push_back(run.text);
        if (run.text == L"答案：B. No" && run.bold) saw_bold_answer = true;
    }
    assert((formulas == std::vector<std::wstring>{
        LR"(\frac{1}{2} - \frac{1}{e})", L"p^*", LR"(E_1 \cap E_2)", L"p^*",
        LR"(R < \|p^{**} - q\| \le cR)", L"p^{**}"
    }));
    assert(saw_bold_answer);
}

static void TestConsecutiveCodeFences() {
    for (const std::string fence : {"```", "~~~", "````"}) {
        for (const std::string newline : {"\n", "\r\n"}) {
            const std::string md =
                fence + newline + "\\(first\\)" + newline + fence + newline +
                "\\(outside\\)" + newline +
                fence + newline + "\\[second\\]" + newline + fence;
            const auto doc = ParseMarkdownDocument(md);
            assert(doc.blocks.size() == 3);
            assert(doc.blocks[0].kind == Block::Kind::CodeBlock);
            assert(doc.blocks[0].code_text == L"\\(first\\)");
            assert(doc.blocks[1].kind == Block::Kind::Paragraph);
            assert(doc.blocks[1].source_line == 3);
            assert(doc.blocks[1].inline_content.runs.size() == 1);
            assert(doc.blocks[1].inline_content.runs[0].kind == InlineRun::Kind::InlineMath);
            assert(doc.blocks[1].inline_content.runs[0].text == L"outside");
            assert(doc.blocks[2].kind == Block::Kind::CodeBlock);
            assert(doc.blocks[2].code_text == L"\\[second\\]");
        }
    }
}

static void TestImagesTablesAndAdmonitions() {
    const std::string md = R"(
![diagram](images/arch%20v1.svg "Architecture")

[![badge](badge.png)](https://example.com)

> [!TIP]
> Useful tip with `inline_code`.

| Name | Score |
| :--- | ---: |
| Alice | 100 |
)";
    auto doc = ParseMarkdownDocument(md, L"D:\\notes\\readme.md");
    bool saw_block_img = false;
    bool saw_linked_img = false;
    bool saw_admonition = false;
    bool saw_table = false;

    for (const auto& b : doc.blocks) {
        if (b.kind == Block::Kind::Image) {
            if (b.image_src == L"images/arch%20v1.svg") {
                saw_block_img = true;
                auto resolved = ResolveDocumentResourcePath(doc.base_dir, b.image_src);
                assert(resolved == L"D:\\notes\\images\\arch v1.svg");
            }
            if (b.image_src == L"badge.png" && b.image_link_href == L"https://example.com") {
                saw_linked_img = true;
            }
        } else if (b.kind == Block::Kind::Admonition) {
            saw_admonition = (b.admonition_kind == AdmonitionKind::Tip);
        } else if (b.kind == Block::Kind::Table) {
            saw_table = (b.table_cols == 2 && b.table_rows.size() == 2);
        }
    }
    assert(saw_block_img);
    assert(saw_linked_img);
    assert(saw_admonition);
    assert(saw_table);
}

static void TestSyntaxHighlighter() {
    auto tokens = HighlightCode(L"int main() { return 42; // hi\n}", "cpp");
    bool has_kw = false, has_num = false, has_cmt = false;
    for (const auto& t : tokens) {
        if (t.kind == TokenKind::Keyword) has_kw = true;
        if (t.kind == TokenKind::Number) has_num = true;
        if (t.kind == TokenKind::Comment) has_cmt = true;
    }
    assert(has_kw && has_num && has_cmt);
}

static void TestWelcomeShowcaseDoc() {
    auto doc = ParseMarkdownDocument(GetWelcomeMarkdownUtf8());
    assert(!doc.outline.empty());
    assert(doc.stats.math_count >= 5);
    assert(doc.stats.code_block_count >= 2);
    assert(doc.stats.word_count > 50);

    // Ensure tight list items (including task lists) retain non-empty paragraph children.
    int list_blocks = 0;
    int non_empty_items = 0;
    int task_items = 0;
    for (const auto& b : doc.blocks) {
        if (b.kind == Block::Kind::List) {
            ++list_blocks;
            for (const auto& li : b.list_items) {
                assert(!li.children.empty());
                ++non_empty_items;
                if (li.is_task) ++task_items;
            }
        }
    }
    assert(list_blocks >= 2);
    assert(non_empty_items >= 7);
    assert(task_items >= 5);
}

static void TestSourceLinesAndSaveRoundtrip() {
    // Line 0: blank
    // Line 1: # First Heading
    // Line 2: $$
    // Line 3: a = 1
    // Line 4: (blank inside $$ collapsed by preprocessor)
    // Line 5: b = 2
    // Line 6: $$
    // Line 7: ## Second Heading
    // Line 8: | C1 | C2 |
    // Line 9: | --- | --- |
    // Line 10: | v1 | v2 |
    const std::string md =
        "\n"
        "# First Heading\n"
        "$$\n"
        "a = 1\n"
        "\n"
        "b = 2\n"
        "$$\n"
        "## Second Heading\n"
        "| C1 | C2 |\n"
        "| --- | --- |\n"
        "| v1 | v2 |\n";
    auto doc = ParseMarkdownDocument(md, L"anchor_test.md");
    assert(doc.outline.size() == 2);
    assert(doc.outline[0].source_line == 1);
    assert(doc.outline[1].source_line == 7);

    bool saw_table = false;
    for (const auto& b : doc.blocks) {
        if (b.kind == Block::Kind::Table) {
            saw_table = true;
            assert(b.table_rows.size() == 2);
            assert(b.table_rows[0].source_line == 8);
            assert(b.table_rows[1].source_line == 10);
        }
    }
    assert(saw_table);

    std::filesystem::path tmp = std::filesystem::temp_directory_path() / "markreader_save_test.md";
    std::wstring err;
    const std::string payload = "# 测试保存\r\n包含中文与 $E=mc^2$ 公式。\r\n";
    assert(SaveTextFileUtf8(tmp.wstring(), payload, err));
    std::string loaded;
    assert(LoadTextFileUtf8(tmp.wstring(), loaded, err));
    assert(loaded == payload);
    std::error_code ec;
    std::filesystem::remove(tmp, ec);
}

static void TestLoadTextEncodings() {
    wchar_t file[MAX_PATH]{};
    const auto temp = std::filesystem::temp_directory_path().wstring();
    assert(GetTempFileNameW(temp.c_str(), L"mre", 0, file));
    auto check = [&](const std::string& bytes, const std::string& expected, bool legacy = false) {
        std::wstring error;
        std::string loaded;
        bool used_legacy_encoding = !legacy;
        assert(SaveTextFileUtf8(file, bytes, error));
        assert(LoadTextFileUtf8(file, loaded, error, &used_legacy_encoding));
        assert(loaded == expected);
        assert(used_legacy_encoding == legacy);
    };
    check("", "");
    check("# UTF-8 中文\n", "# UTF-8 中文\n");
    check("\xEF\xBB\xBF# 中文", "# 中文");
    check(std::string("\xFF\xFE\x2D\x4E\x87\x65", 6), "中文");
    check(std::string("\xFE\xFF\x4E\x2D\x65\x87", 6), "中文");
    DWORD system_page = 0;
    GetLocaleInfoEx(LOCALE_NAME_SYSTEM_DEFAULT, LOCALE_IDEFAULTANSICODEPAGE | LOCALE_RETURN_NUMBER,
                    reinterpret_cast<wchar_t*>(&system_page), sizeof(system_page) / sizeof(wchar_t));
    if (system_page == 936) {
        check("# \xD6\xD0\xCE\xC4\n", "# 中文\n", true);
        check("# \xC4\xE3\xBA\xC3\xCA\xC0\xBD\xE7\n", "# 你好世界\n", true);
        check("# \xCA\xFD\n", "# 数\n", true);
    }
    if (system_page == 936 || system_page == 1252) {
        check("# R\xE9sum\xE9\n", "# Résumé\n", true);
    }

    // The detector is optional on older versions of Windows.
    HMODULE icu = LoadLibraryExW(L"icu.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (icu) {
        const bool has_detector = GetProcAddress(icu, "ucsdet_detect") != nullptr;
        FreeLibrary(icu);
        if (has_detector) {
            auto check_code_page = [&](UINT page, const wchar_t* text) {
                const int size = WideCharToMultiByte(page, 0, text, -1, nullptr, 0, nullptr, nullptr);
                assert(size > 1);
                std::string bytes(size, '\0');
                assert(WideCharToMultiByte(page, 0, text, -1, bytes.data(), size, nullptr, nullptr) == size);
                bytes.pop_back();
                check(bytes, WideToUtf8(text), true);
            };
            check_code_page(54936, L"# 中文标题\U00020000\n\n这是用于检测简体中文编码的 Markdown 文件。");
            check_code_page(950, L"# 繁體中文標題\n\n這是一份用於測試編碼偵測的文件。我們正在閱讀文字。");
            check_code_page(932, L"# 日本語のタイトル\n\nこれは文字コードを検出するためのテスト文書です。");
            check_code_page(949, L"# 한글 제목\n\n이 문서는 문자 인코딩을 자동으로 확인하기 위한 테스트입니다.");
            check_code_page(1252, L"# Résumé\n\nCafé déjà vu, naïve façade. “Voilà!”");
            check_code_page(1251, L"# Пример\n\nПроверка автоматического определения кодировки русского текста.");
        }
    }
    std::filesystem::remove(file);
}

static void TestMarkdownSourceHighlighter() {
    MarkdownFenceState st;
    auto h = HighlightMarkdownLine(L"# 标题 [链接](https://example.com) $x^2$", st);
    bool has_preproc = false, has_bold = false, has_string = false;
    for (const auto& sp : h) {
        if (sp.kind == TokenKind::Preprocessor) has_preproc = true;
        if (sp.bold) has_bold = true;
        if (sp.kind == TokenKind::String) has_string = true;
    }
    assert(has_preproc && has_bold && has_string);

    auto f0 = HighlightMarkdownLine(L"```cpp", st);
    (void)f0;
    assert(st.in_code_fence && st.fence_lang == "cpp");
    auto c1 = HighlightMarkdownLine(L"int val = 42;", st);
    bool saw_kw = false, saw_num = false;
    for (const auto& sp : c1) {
        if (sp.kind == TokenKind::Keyword) saw_kw = true;
        if (sp.kind == TokenKind::Number) saw_num = true;
    }
    assert(saw_kw && saw_num);
    HighlightMarkdownLine(L"```", st);
    assert(!st.in_code_fence);
}

static void TestSourceEditorUndoRedoAndFind() {
    SourceEditor ed;
    // 1. Coalesced typing + space boundary Undo/Redo & IsModified tracking (LF preserved)
    ed.SetDocument("alpha\nbeta\ngamma");
    assert(!ed.IsModified());
    assert(ed.OnChar(L'X'));
    assert(ed.OnChar(L'Y'));
    assert(ed.OnChar(L' '));
    assert(ed.IsModified());
    assert(ed.GetUtf8() == "XY alpha\nbeta\ngamma");

    assert(ed.Undo());
    assert(ed.GetUtf8() == "XYalpha\nbeta\ngamma");
    assert(ed.Undo());
    assert(ed.GetUtf8() == "alpha\nbeta\ngamma");
    assert(!ed.IsModified());

    // Regression test: Redo must restore the new text rather than deleting the line
    assert(ed.Redo());
    assert(ed.GetUtf8() == "XYalpha\nbeta\ngamma");
    assert(ed.Redo());
    assert(ed.GetUtf8() == "XY alpha\nbeta\ngamma");
    assert(ed.IsModified());

    // 2. Multi-line selection + replace + Undo/Redo + Find + CRLF preservation
    SourceEditor crlf_ed;
    crlf_ed.SetDocument("hello world\r\nsecond line\r\n");
    crlf_ed.SelectAll();
    crlf_ed.PasteText(L"ONE\nTWO\nTHREE");
    assert(crlf_ed.GetUtf8() == "ONE\r\nTWO\r\nTHREE");
    assert(crlf_ed.Undo());
    assert(crlf_ed.GetUtf8() == "hello world\r\nsecond line\r\n");
    assert(!crlf_ed.IsModified());
    assert(crlf_ed.Redo());
    assert(crlf_ed.GetUtf8() == "ONE\r\nTWO\r\nTHREE");

    auto matches = crlf_ed.FindAllMatches(L"two");
    assert(matches.size() == 1);
    assert(matches[0].line == 1 && matches[0].start == 0 && matches[0].length == 3);
}

static void TestMathLayout(const ThemePalette& theme, ImageCache& images) {
    auto& math = MathEngine::Instance();
    for (const auto* prefix : {LR"(\underbrace{a+b+c+d+e+f}_{\text{)",
                               LR"(\overbrace{a+b+c+d+e+f}^{\text{)"}) {
        const auto short_label = math.GetOrParse(std::wstring(prefix) + L"label}}", false);
        const auto wide_label = math.GetOrParse(std::wstring(prefix) + L"label label label label label label}}", false);
        assert(short_label && wide_label);
        short_label->setTextSize(20.0f);
        wide_label->setTextSize(20.0f);
        assert(wide_label->getWidth() > short_label->getWidth());
        assert(std::abs(wide_label->getHeight() - short_label->getHeight()) <= 1);
    }

    // Wide enough to trigger inline splitting at this viewport; only the
    // relation before the outer environment is a valid split point.
    const std::string env = R"(\begin{aligned} x &= a+b+c+d+e+f+g+h+i+j \\ y &= \begin{matrix}p+q&r+s\end{matrix}+k \end{aligned})";
    DocumentLayout layout;
    layout.Build(ParseMarkdownDocument("$" + env + "$"), 600.0f, 100, true, theme, images);
    assert(layout.ExtractAllText() == Utf8ToWide("$" + env + "$"));

    layout.Build(ParseMarkdownDocument("$abc=" + env + "$"), 600.0f, 100, true, theme, images);
    assert(layout.ExtractAllText() == Utf8ToWide("$abc= " + env + "$"));
}

static void TestDocumentLayoutHorizontalShift() {
    // Pure metric checks across desktop-wide vs narrow viewports.
    const auto wide_a = DocumentLayout::ComputeHorizontalMetrics(1040.0f, 100, true);
    const auto wide_b = DocumentLayout::ComputeHorizontalMetrics(960.0f, 100, true);
    assert(std::abs(wide_a.content_width - 780.0f) < 0.01f);
    assert(std::abs(wide_a.content_width - wide_b.content_width) < 0.01f);
    assert(std::abs((wide_a.content_left - wide_b.content_left) - 40.0f) < 0.01f);

    const auto narrow_a = DocumentLayout::ComputeHorizontalMetrics(760.0f, 100, true);
    const auto narrow_b = DocumentLayout::ComputeHorizontalMetrics(700.0f, 100, true);
    assert(narrow_b.content_width < narrow_a.content_width - 1.0f);

    HWND hwnd = CreateWindowExW(
        0, L"STATIC", L"MarkReaderLayoutTest", WS_POPUP,
        0, 0, 128, 128, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!hwnd) return;

    D2DContext d2d;
    if (d2d.Initialize(hwnd, 128, 128, 96.0f)) {
        ImageCache images;
        const auto& theme = GetThemePalette(ThemeMode::Light);
        TestMathLayout(theme, images);
        const std::string rich_md = R"(
# Top Heading

Paragraph with [a link](https://example.com) and inline $E=mc^2$ math.

> Blockquote line

> [!NOTE]
> Admonition text

- [x] Done task
- Bullet one

```cpp
// Long unbreakable code line to force horizontal scroll bar metrics in the block
int very_long_identifier_name_that_exceeds_width = 123456789 + 987654321 + 111111111 + 222222222 + 333333333;
```

$$
\int_0^1 x^2\,dx = \frac{1}{3}
$$

| Col1 | Col2 |
| --- | --- |
| Left cell [ref](#top-heading) | Right cell |
)";
        auto doc = ParseMarkdownDocument(rich_md, L"shift_test.md");

        DocumentLayout shifted;
        shifted.Build(doc, 1040.0f, 100, true, theme, images);
        const float orig_left = shifted.ContentLeft();
        assert(shifted.TryShiftViewport(960.0f, 100, true));
        assert(std::abs((orig_left - shifted.ContentLeft()) - 40.0f) < 0.01f);

        DocumentLayout reference;
        reference.Build(doc, 960.0f, 100, true, theme, images);

        assert(std::abs(shifted.ContentLeft() - reference.ContentLeft()) < 0.01f);
        assert(std::abs(shifted.ContentWidth() - reference.ContentWidth()) < 0.01f);
        assert(std::abs(shifted.TotalHeight() - reference.TotalHeight()) < 0.01f);
        assert(shifted.CodeBlocks().size() == reference.CodeBlocks().size());
        assert(shifted.MathBlocks().size() == reference.MathBlocks().size());
        assert(shifted.Tables().size() == reference.Tables().size());

        auto eq_rect = [](const D2D1_RECT_F& a, const D2D1_RECT_F& b) {
            return std::abs(a.left - b.left) < 0.05f &&
                   std::abs(a.top - b.top) < 0.05f &&
                   std::abs(a.right - b.right) < 0.05f &&
                   std::abs(a.bottom - b.bottom) < 0.05f;
        };
        assert(eq_rect(shifted.CodeBlocks()[0].copy_btn_rect, reference.CodeBlocks()[0].copy_btn_rect));
        assert(eq_rect(shifted.CodeBlocks()[0].body_rect, reference.CodeBlocks()[0].body_rect));
        assert(eq_rect(shifted.MathBlocks()[0].card_rect, reference.MathBlocks()[0].card_rect));
        assert(eq_rect(shifted.MathBlocks()[0].copy_btn_rect, reference.MathBlocks()[0].copy_btn_rect));
        assert(eq_rect(shifted.Tables()[0].body_rect, reference.Tables()[0].body_rect));
        assert(eq_rect(shifted.Tables()[0].rows[0].rect, reference.Tables()[0].rows[0].rect));

        // HitTest on shifted copy-code button and table link must match reference build.
        const auto& btn = reference.CodeBlocks()[0].copy_btn_rect;
        const float bx = (btn.left + btn.right) * 0.5f;
        const float by = (btn.top + btn.bottom) * 0.5f;
        const auto hit_s = shifted.HitTest(bx, by);
        const auto hit_r = reference.HitTest(bx, by);
        assert(hit_s.target == HitTestResult::Target::CopyCodeBtn && hit_r.target == hit_s.target);

        const auto& tbl = reference.Tables()[0];
        const float lx = tbl.body_rect.left + 80.0f;
        const float ly = tbl.rows[1].rect.top + 16.0f;
        const auto tbl_hit_s = shifted.HitTest(lx, ly);
        const auto tbl_hit_r = reference.HitTest(lx, ly);
        assert(tbl_hit_s.target == tbl_hit_r.target);
        assert(tbl_hit_s.url == tbl_hit_r.url);

        // Parameter changes that alter measure or zoom/sidebar must fall back cleanly.
        assert(!shifted.TryShiftViewport(760.0f, 100, true));
        assert(!shifted.TryShiftViewport(960.0f, 110, true));
        assert(!shifted.TryShiftViewport(960.0f, 100, false));

        auto height = [&](const char* md) {
            DocumentLayout layout;
            layout.Build(ParseMarkdownDocument(md), 960.0f, 100, true, theme, images);
            return layout.TotalHeight();
        };
        const float soft_break = height("First line\nSecond line");
        assert(soft_break > height("First line Second line"));
        assert(std::abs(soft_break - height("First line  \nSecond line")) < 0.01f);
        assert(soft_break < height("First line\n\nSecond line"));

        auto table_doc = ParseMarkdownDocument(
            "| A | B |\n| --- | --- |\n| first | a long line with $a+b+c+d+e+f+g+h+i=j$ |\n");
        DocumentLayout resized;
        resized.Build(table_doc, 960, 100, true, theme, images);
        auto check_resize = [&](int zoom) {
            resized.Build(table_doc, 360, zoom, true, theme, images, LayoutChange::ViewportOnly);
            DocumentLayout fresh;
            fresh.Build(table_doc, 360, zoom, true, theme, images);
            assert(resized.Tables().size() == 1 && fresh.Tables().size() == 1);
            assert(resized.Tables()[0].col_widths == fresh.Tables()[0].col_widths);
            assert(eq_rect(resized.Tables()[0].rows.back().rect, fresh.Tables()[0].rows.back().rect));
            assert(resized.ExtractAllText() == fresh.ExtractAllText());
        };
        check_resize(100);
        check_resize(150);
        table_doc = ParseMarkdownDocument("| New | B | C |\n| --- | --- | --- |\n| x | y | z |");
        resized.Build(table_doc, 960, 150, true, theme, images);
        check_resize(150);

        MathEngine::Instance().Shutdown();
    }
    DestroyWindow(hwnd);
}

static void TestUpdateVersion() {
    const std::wstring prefix = L"https://github.com/cxm1024/MarkReader/releases/tag/";
    auto newer = [&](const wchar_t* tag) { return NewerReleaseTag(prefix + tag, L"v1.2.0"); };
    assert(newer(L"v1.10.0") == L"v1.10.0");
    assert(newer(L"v1.2.1") == L"v1.2.1");
    std::wstring padded_location = prefix + L"v1.2.1";
    padded_location.push_back(L'\0');
    padded_location.append(L"\r\n");
    assert(NewerReleaseTag(padded_location, L"v1.2.0") == L"v1.2.1");
    assert(newer(L"v2.0.0") == L"v2.0.0");
    assert(newer(L"v1.2.0").empty());
    assert(newer(L"v1.1.99").empty());
    for (const auto* tag : {L"2.0.0", L"v2.0", L"v2.0.0.0", L"v2.0.0-rc.1", L"v02.0.0", L"v2.0.0/"}) {
        assert(newer(tag).empty());
    }
    assert(NewerReleaseTag(L"https://github.com/other/MarkReader/releases/tag/v2.0.0", L"v1.2.0").empty());
}

int main() {
    TestUpdateVersion();
    TestMarkdownOutlineAndSlugs();
    TestOutlineMathRanges();
    TestParagraphLineBreaks();
    TestStrictListIndentation();
    TestInlineAndDisplayMath();
    TestMarkdownPunctuationInsideMath();
    TestConsecutiveCodeFences();
    TestImagesTablesAndAdmonitions();
    TestSyntaxHighlighter();
    TestWelcomeShowcaseDoc();
    TestSourceLinesAndSaveRoundtrip();
    TestLoadTextEncodings();
    TestMarkdownSourceHighlighter();
    TestSourceEditorUndoRedoAndFind();
    TestDocumentLayoutHorizontalShift();
    std::cout << "All MarkReader unit tests passed.\n";
    return 0;
}
