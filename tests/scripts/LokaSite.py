#!/usr/bin/env python3
"""Exercise the published Loka pages through the shipping CLI."""
from html.parser import HTMLParser
from pathlib import Path
import re
import stat
import subprocess
import sys
import tempfile
from urllib.parse import urlsplit
from xml.etree.ElementTree import TreeBuilder, tostring


REPO = "https://github.com/SimplySmirkySoftware/Loka"
PAGES = {
    "index.html": ("Loka", "Loka", [
        "start.html", "tour.html", REPO + "/blob/main/README.md#supported-target-environments",
        REPO + "/blob/main/docs/ProgrammingGuide.en.md", REPO, REPO + "/releases"]),
    "start.html": ("Get started with Loka", "Get started", [
        REPO + "/blob/main/docs/environments.md", "index.html"]),
    "tour.html": ("Loka in five slides", "Loka", ["start.html", "index.html", REPO]),
}
COMMANDS = ["cmake --preset testing", "cmake --build --preset testing", "ctest --preset testing"]


class PageParser(HTMLParser):
    """Collect the writer's HTML elements with decoded character data."""
    def __init__(self):
        super().__init__()
        self.tree = TreeBuilder()

    def handle_starttag(self, tag, attrs):
        self.tree.start(tag, dict(attrs))
        if tag in ("meta", "link", "img"):
            self.tree.end(tag)

    def handle_endtag(self, tag):
        self.tree.end(tag)

    def handle_data(self, data):
        self.tree.data(data)


def page_tree(html):
    parser = PageParser()
    parser.feed(html)
    parser.close()
    return parser.tree.close()


def files(directory, sheet):
    assert {p.name for p in directory.iterdir()} == set(PAGES) | {"site.css"}
    for path in directory.iterdir():
        assert path.is_file() and stat.S_IMODE(path.stat().st_mode) == 0o644
        assert path.stat().st_size > 0
    assert (directory / "site.css").read_bytes() == sheet.read_bytes()


def target_environments(root):
    main = root.find("body/main")
    assert main is not None
    tags = [child.tag for child in main]
    assert "pre" in tags
    sample = tags.index("pre")
    assert tags[sample:sample + 4] == ["pre", "h2", "table", "ul"]
    assert main[sample + 1].text == "Target environments"
    assert len(root.findall(".//table")) == 1
    table = main[sample + 2]
    headers = table.findall("thead/tr")
    assert len(headers) == 1
    assert [cell.tag for cell in headers[0]] == ["th"] * 3
    assert [cell.text for cell in headers[0]] == ["Platform", "Status", "Details"]
    rows = table.findall("tbody/tr")
    assert len(rows) == 4
    for row in rows:
        assert [cell.tag for cell in row] == ["td"] * 3
    assert [(row[0].text, row[1].text) for row in rows] == [
        ("Classic Mac OS / Toolbox", "active"),
        ("macOS / Cocoa", "active"),
        ("Modern Windows", "active"),
        ("Linux / WSL", "headless"),
    ]


def tour_slides(root, home):
    assert root.tag == "html" and root.get("lang") == "en" and root.get("class") == "deck"
    main = root.find("body/main")
    assert main is not None
    assert [child.tag for child in main] == ["section"] * 5
    assert [[child.tag for child in slide] for slide in main] == [
        ["h1", "p", "p"], ["h2", "ul"], ["h2", "p", "pre"], ["h2", "table"], ["h2", "p", "ul"],
    ]
    assert [item.text for item in main[1].findall("ul/li")] == [
        "One declarative model is shared across platforms.",
        "Application logic stays in portable C++98 code.",
        "Each native UI target maps that structure onto native windowing and drawing APIs.",
    ]
    items = main[4].findall("ul/li")
    assert [[child.tag for child in item] for item in items] == [["a"]] * 3
    assert [(item[0].text, item[0].get("href")) for item in items] == list(zip(
        ["Get started", "Home", "Source on GitHub"], PAGES["tour.html"][2]))

    assert main[2].find("pre/code") is not None
    for slide, tag in [(main[2], "pre"), (main[3], "table")]:
        assert tostring(slide.find(tag)) == tostring(home.find("body/main/" + tag)), tag


def pages(directory):
    roots = {name: page_tree((directory / name).read_text(encoding="utf-8")) for name in PAGES}
    for name, (title, heading, destinations) in PAGES.items():
        root = roots[name]
        assert [node.text for node in root.findall("head/title")] == [title]
        assert [node.text for node in root.iter("h1")] == [heading]
        assert [n.get("href") for n in root.findall('head/link[@rel="stylesheet"]')] == ["site.css"]
        blocks = list(root.iter("pre"))
        assert len(blocks) == 1
        code = "".join(blocks[0].itertext())
        assert code.strip()
        if name == "tour.html":
            tour_slides(root, roots["index.html"])
        else:
            assert "deck" not in root.get("class", "").split()
        if name == "start.html":
            assert code.splitlines() == COMMANDS
            assert [n.text for n in root.findall(".//p/code")] == ["example"]
        elif name == "index.html":
            target_environments(root)
        assert len(root.findall(".//ul/li/a")) == len(destinations)

    sheet = (directory / "site.css").read_text(encoding="utf-8")
    for selector, declaration in [("table", "border-collapse: collapse"),
                                  ("th, td", "border-bottom: 1px solid #9a8050")]:
        rule = re.search(r"^" + re.escape(selector) + r"\s*\{([^{}]*)\}", sheet, re.M)
        assert rule is not None, selector
        assert declaration in [item.strip() for item in rule[1].split(";")], selector


def images_are_local(root, emitted):
    for image in root.iter("img"):
        src = image.get("src")
        if not src or "/" in src or urlsplit(src).scheme or src not in emitted:
            return False
        if not src.endswith((".png", ".jpg", ".gif")):  # The writer's image suffixes; a page or stylesheet is no image.
            return False
    return True


def check_page(html, directory, emitted, expected):
    root = page_tree(html)
    assert images_are_local(root, emitted)
    assert [a.get("href") for a in root.iter("a")] == expected
    assert [a.get("href") for a in root.findall(".//ul/li/a")] == expected
    for node in root.iter():
        if "href" in node.attrib:
            href = node.attrib["href"]
            url = urlsplit(href)
            if url.scheme or url.netloc:
                assert href.startswith(REPO)
            else:
                target = (directory / url.path).resolve()
                assert target.parent == directory.resolve() and target.is_file()


def links(directory):
    emitted = {p.name for p in directory.iterdir() if p.is_file()}
    control = page_tree('<p><img src="map.png"></p>')
    assert images_are_local(control, {"map.png"})
    assert not images_are_local(control, set())
    assert not images_are_local(page_tree('<p><img src="site.css"></p>'), {"site.css"})
    for name, (_, _, expected) in PAGES.items():
        html = (directory / name).read_text(encoding="utf-8")
        check_page(html, directory, emitted, expected)
        # No published page has an image yet, so prove the page check itself refuses a missing one.
        broken = html.replace("</main>", '<p><img src="missing.png" alt=""></p></main>')
        assert broken != html
        try:
            check_page(broken, directory, emitted, expected)
        except AssertionError:
            continue
        raise AssertionError(name + ": a missing image passed the page check")


def parse(directory):
    try:
        import html5lib
    except ModuleNotFoundError as error:
        if error.name != "html5lib":
            raise
        print("[skip] html5lib not installed")
        return 77
    for name in PAGES:
        root = html5lib.HTMLParser(strict=True, namespaceHTMLElements=False).parse(
            (directory / name).read_text(encoding="utf-8"))
        path = "body/main/section[1]/h1" if name == "tour.html" else "body/main/h1"
        assert root.findtext(path) == PAGES[name][1]
    return 0


def main():
    if not __debug__:
        sys.exit("LokaSite.py checks with assert; run it without Python optimization")
    case, tool, stylesheet = sys.argv[1:]
    with tempfile.TemporaryDirectory() as temp:
        directory = Path(temp) / "out"
        directory.mkdir()
        sheet = Path(stylesheet)
        if case == "Files":
            sheet = Path(temp) / "custom.css"
            sheet.write_bytes(b"/* supplied by the caller */\r\n" + Path(stylesheet).read_bytes())
        subprocess.run([tool, directory, sheet], check=True)
        if case == "Files":
            files(directory, sheet)
        elif case == "Pages":
            pages(directory)
        elif case == "Links":
            links(directory)
        elif case == "Parse":
            return parse(directory)
        else:
            raise ValueError(case)
    return 0


if __name__ == "__main__":
    sys.exit(main())
