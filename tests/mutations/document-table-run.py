#!/usr/bin/env python3
"""Exercise the document table's capture, projection and export contracts."""
from pathlib import Path

from document_mutations import main

ROOT = Path(__file__).resolve().parents[2]
DOC = ROOT / "common/app/doc"
MD = DOC / "Markdown.hpp"
HTML = DOC / "Html.hpp"
TABLE = DOC / "Table.hpp"
ADMISSION = "if (!this->acceptsBlock())\n              return false;\n            this->table_ = TableProgress::needHeader();"
MUTATIONS = [
    ("drop-delimiter", MD, "this->writeLines(this->depth, delimiter, std::string(), false);",
     "", "Blocks"),
    ("unescaped-pipe", MD, "if (cell[j] == '|')", "if (false)", "Blocks"),
    ("bare-edge-space", MD, "EdgeSpace(v) && edges.contains", "v != ' ' && EdgeSpace(v) && edges.contains", "Blocks"),
    ("unprotected-paragraph", MD, "ProtectTableDelimiter(body);", "", "Paragraphs"),
    ("header-data-cell", HTML, 'row.header() ? "<th>" : "<td>"', '"<td>"', "Blocks"),
    ("header-only-body", HTML, 'if (!headerOnly)\n              this->fragment += "</tbody>\\n";',
     'if (headerOnly) this->fragment += "<tbody>\\n";\n            this->fragment += "</tbody>\\n";', "Blocks"),
    ("admit-list", DOC / "detail/ContainerWriter.hpp", ADMISSION,
     ADMISSION.replace("!this->acceptsBlock()", "!this->acceptsBlock() && !frames[depth].isList()"), "Grammar"),
    ("second-header", TABLE, "RowProps(this->cells_, count, store.childrenCount() == 0)",
     "RowProps(this->cells_, count, store.childrenCount() <= 1)", "Blocks"),
    ("duplicate-placement", TABLE, "if (this->position_ == Committed)\n              return;", "", "Placement"),
    ("ignore-alias", TABLE, "return count == static_cast<unsigned>(this->position_) && width == committedWidth;",
     "return width == committedWidth;", "Placement"),
    ("reopen-refused", TABLE, "this->position_ = Refused;", "this->position_ = Open0;", "Failure"),
    ("plain-header", TABLE, "TextStyle().weight(TEXT_WEIGHT_BOLD) + cell", "cell", "Screen"),
]

if __name__ == "__main__":
    main(ROOT, "Table", MUTATIONS)
