#include "test/test_helpers.h"

#include "scrapers/ScraperUtils.h"
#include "scrapers/imdb/ImdbJsonParser.h"

using namespace mediaelch;

TEST_CASE("IMDb reference JSON tolerates script attribute variations", "[scrapers][imdb]")
{
    const QString json = R"({"props":{"pageProps":{"mainColumnData":{"id":"tt0322259","titleText":{"text":"2 Fast 2 Furious"}}}}})";
    const auto parse = [&json](const QString& tag) {
        return scraper::ImdbJsonParser::parseFromReferencePage(
            tag + json + QStringLiteral("</script>"), Locale::English);
    };
    const auto usual = parse(QStringLiteral("<script id=\"__NEXT_DATA__\" type=\"application/json\">"));
    const auto reordered = parse(QStringLiteral("<script type='application/json' id='__NEXT_DATA__'>"));
    REQUIRE(usual.title.hasValue());
    REQUIRE(reordered.title.hasValue());
    CHECK(usual.title.value == "2 Fast 2 Furious");
    CHECK(reordered.title.value == usual.title.value);
    CHECK(reordered.imdbId == ImdbId("tt0322259"));
    CHECK_FALSE(parse(QStringLiteral("<script data-id=\"__NEXT_DATA__\">")).title.hasValue());
    CHECK_FALSE(parse(QStringLiteral("<script id=\"__NEXT_DATA__'>")).title.hasValue());
    const QString decoy = QStringLiteral("<script data-info=\" id='__NEXT_DATA__'\">not JSON</script>");
    const auto afterDecoy = scraper::ImdbJsonParser::parseFromReferencePage(
        decoy + QStringLiteral("<script data-info='a > b' id=\"__NEXT_DATA__\">") + json
            + QStringLiteral("</script>"),
        Locale::English);
    REQUIRE(afterDecoy.title.hasValue());
    CHECK(afterDecoy.title.value == usual.title.value);
    CHECK_FALSE(scraper::ImdbJsonParser::parseFromReferencePage(decoy, Locale::English).title.hasValue());
    CHECK_FALSE(parse(QStringLiteral("<script id=\"__next_data__\">")).title.hasValue());
    const auto afterLowercaseId = parse(QStringLiteral(
        "<script id=\"__next_data__\">{}</script><SCRIPT ID='__NEXT_DATA__'>"));
    REQUIRE(afterLowercaseId.title.hasValue());
    CHECK(afterLowercaseId.title.value == usual.title.value);
    CHECK(parse(QStringLiteral("<script async ID = __NEXT_DATA__ type=application/json>")).title.hasValue());
    CHECK_FALSE(parse(QStringLiteral("<script id=__next_data__>")).title.hasValue());
    const auto afterScriptText = parse(QStringLiteral(
        "<script>const text = '<script id=\"__NEXT_DATA__\">';</script><script id=\"__NEXT_DATA__\">"));
    REQUIRE(afterScriptText.title.hasValue());
    CHECK(afterScriptText.title.value == usual.title.value);
    const auto afterCommentedOpener = parse(QStringLiteral(
        "<!-- <script> --><script id=\"__NEXT_DATA__\">"));
    REQUIRE(afterCommentedOpener.title.hasValue());
    CHECK(afterCommentedOpener.title.value == usual.title.value);
    const auto afterCommentedScript = parse(QStringLiteral(
        "<!-- <script id=\"__NEXT_DATA__\">{}</script> --><script id=\"__NEXT_DATA__\">"));
    REQUIRE(afterCommentedScript.title.hasValue());
    CHECK(afterCommentedScript.title.value == usual.title.value);
    const auto afterScriptCommentMarker = parse(QStringLiteral(
        "<script>const text = '<!--';</script><script id=\"__NEXT_DATA__\">"));
    CHECK(afterScriptCommentMarker.title.hasValue());
    CHECK_FALSE(parse(QStringLiteral("<!-- <script id=\"__NEXT_DATA__\">")).title.hasValue());
    CHECK(parse(QStringLiteral("<div data-info=\"<!--\"></div><script id=\"__NEXT_DATA__\">")).title.hasValue());
    CHECK(parse(QStringLiteral("<div data-info='<script id=\"__NEXT_DATA__\">'></div>"
                               "<script id=\"__NEXT_DATA__\">")).title.hasValue());
    CHECK(parse(QStringLiteral("<style>/* <!-- <script> */</style><script id=\"__NEXT_DATA__\">"))
              .title.hasValue());
    CHECK(parse(QStringLiteral("1 < 2 <script id=\"__NEXT_DATA__\">")).title.hasValue());
    CHECK(parse(QStringLiteral("<scriptable data-info=\"<!--\"></scriptable>"
                               "<STYLE>/* <script> */</STYLE ><script id=\"__NEXT_DATA__\">"))
              .title.hasValue());
    CHECK(parse(QStringLiteral("<script>const text = '</scripture>';</SCRIPT ><script id=\"__NEXT_DATA__\">"))
              .title.hasValue());
}

TEST_CASE("HTML normalization", "[scrapers]")
{
    SECTION("HTML entities")
    {
        CHECK(removeHtmlEntities("<p>Fish &amp; chips</p>") == "Fish & chips");
        CHECK(removeHtmlEntities("").isEmpty());
    }

    SECTION("Unicode whitespace")
    {
        QString noSpaces;
        removeUnicodeSpaces(noSpaces);
        CHECK(noSpaces.isEmpty());

        QString spaces = QString::fromUtf8("a\u00a0\u200b  b\t\nc");
        removeUnicodeSpaces(spaces);
        CHECK(spaces == "a b c");
    }

    SECTION("HTML normalization")
    {
        CHECK(normalizeFromHtml("<p>first\n\nsecond</p>") == "first second");
    }
}

TEST_CASE("normalizeFromHtml combines HTML and whitespace normalization", "[scrapers]")
{
    CHECK(normalizeFromHtml("<p>A&nbsp; &amp; B</p>") == "A & B");
    CHECK(normalizeFromHtml("").isEmpty());
}
