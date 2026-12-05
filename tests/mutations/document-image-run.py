#!/usr/bin/env python3
"""Run the image dispatch, projection, grammar and spelling mutations."""
from pathlib import Path

from document_mutations import main

ROOT = Path(__file__).resolve().parents[2]
DOC = ROOT / "common/app/doc"
IMAGE = DOC / "Image.hpp"
SCREEN = DOC / "Image.cpp"
PROJECTION = DOC.parent / "ImageProjection.hpp"
PACK_LOAD = "return source.load(this->props.source, context, out);"
TAG = DOC / "detail/HtmlImage.hpp"
FRAMES = DOC / "detail/ContainerWriter.hpp"
MUTATIONS = [
    ("skip-image-dispatch", IMAGE, "class ImageNode : public BlockNode<ImageProps>",
     "class ImageNode : public scene::ComponentNodeWithProps<ImageProps>", "Markdown",
     (": BlockNode<ImageProps>(props)", ": scene::ComponentNodeWithProps<ImageProps>(props)")),
    ("retain-old-image-projection", PROJECTION,
     "if (node.lifecycleFact() == scene::NODE_FACT_ATTACHED)\n            project(node);",
     "/* skip retained projection */", "FileProjection"),
    ("pack-refusal-reads-file", SCREEN, PACK_LOAD,
     "{ if (source.load(this->props.source, context, out)) return true; }", "PackRefusals"),
    ("good-pack-reads-file", SCREEN, PACK_LOAD,
     "return source.load(this->props.source, context, out)"
     " && LoadFileImage(context, app::detail::PortableImageFile(this->props.source), out);", "PackSelection"),
    ("source-handle-equals", SCREEN, "this->props.compareSource(incoming) != 0;",
     "!this->props.source.equals(incoming.source);", "PackLifecycle"),
    ("size-rereads-picture", SCREEN, "this->props.compareSource(incoming) != 0;",
     "this->props.compareSource(incoming) != 0 || this->props.size < incoming.size"
     " || incoming.size < this->props.size;", "PackLifecycle"),
    ("skip-detach-drop", SCREEN, "Projection::drop(*this);", "/* keep image */", "PackLifecycle"),
    ("skip-fact-drop", SCREEN, "Projection::lifecycleChanged(*this, next);", "(void)next;", "PackLifecycle"),
    ("replace-with-empty-on-refusal", SCREEN, PACK_LOAD,
     "{ if (!source.load(this->props.source, context, out)) out = core::resource::Image::Empty(); return true; }",
     "PackLifecycle"),
    ("publish-failed-load", PROJECTION, "context && node.readImage(context, *window, next)",
     "context && (node.readImage(context, *window, next), true)", "FileProjection"),
    ("allow-list-image", FRAMES, "!this->acceptsBlock() || !CollectDocumentLine(p.source",
     "!CollectDocumentLine(p.source", "Html"),
    ("body-escape-alt", TAG, "AppendHtmlByte(out, alt[i], true);",
     "AppendHtmlByte(out, alt[i], false);", "Html"),
    ("literal-destination", DOC / "Markdown.hpp", "CloseMarkdownLink(body, source.c_str());",
     'body += "](<" + source + ">)";', "Markdown"),
    ("html-omit-size", DOC / "Html.hpp", "if (!AppendHtmlImage(this->fragment, source, alt, size))",
     "(void)size; if (!AppendHtmlImage(this->fragment, source, alt, 0))", "Html"),
    ("markdown-omit-size", DOC / "Markdown.hpp", "AppendHtmlImage(tag, source, alt, size)",
     "AppendHtmlImage(tag, source, alt, 0)", "Markdown"),
    ("allow-zero-size", TAG, "if (size && (!size->width() || !size->height()))", "if (false)", "Render"),
    ("discard-hook-result", FRAMES, "return static_cast<Writer &>(*this).image(source, alt, p.size.get());",
     "static_cast<Writer &>(*this).image(source, alt, p.size.get()); return true;", "Html"),
    ("ignore-size-order", IMAGE, "label ? label < 0 : this->size < other.size", "label < 0", "RetainedSize"),
    ("allow-empty-source", FRAMES, " || source.empty()", "", "Markdown"),
]

if __name__ == "__main__":
    main(ROOT, "Image", MUTATIONS)
