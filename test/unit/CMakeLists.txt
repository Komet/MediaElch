add_executable(mediaelch_unit_test)

target_sources(
  mediaelch_unit_test
  PRIVATE
    main.cpp
    database/testDatabaseId.cpp
    data/testImdbId.cpp
    data/testLocale.cpp
    data/testTmdbId.cpp
    data/testWikidataId.cpp
    data/testMusicServiceIds.cpp
    data/testSubtitle.cpp
    data/testCertification.cpp
    data/testRating.cpp
    data/testResumeTime.cpp
    export/test.ExportTemplateLoader.cpp
    export/testCsvExport.cpp
    export/testCsvMovieExport.cpp
    export/testCsvTvShowExport.cpp
    export/testCsvTvEpisodeExport.cpp
    export/testCsvConcertExport.cpp
    export/testCsvMusicExport.cpp
    export/testTableWriter.cpp
    file/testNameFormatter.cpp
    file/testStackedBaseName.cpp
    globals/testVersionInfo.cpp
    globals/testTime.cpp
    globals/testHelper.cpp
    media/testFilenameUtils.cpp
    media/testPath.cpp
    media/testFileFilter.cpp
    media/testImageUtils.cpp
    network/testNetworkRequest.cpp
    network/testDownloadManager.cpp
    model/testMovieModel.cpp
    model/testTvShowModel.cpp
    model/testConcertModel.cpp
    model/testMusicModel.cpp
    model/testActorModel.cpp
    model/testRatingModel.cpp
    model/testImageModel.cpp
    movie/testMovieFileSearcher.cpp
    renamer/testPlaceholderParser.cpp
    renamer/testRenamer.cpp
    scrapers/testImdbTvEpisodeParser.cpp
    scrapers/custom_movie_scraper/StubMovieScraper.cpp
    scrapers/custom_movie_scraper/testCustomMovieScraper.cpp
    scrapers/testTmdbMovieSearchJob.cpp
    scrapers/testMovieMerger.cpp
    scrapers/testScraperUtils.cpp
    settings/testAdvancedSettings.cpp
    tv_shows/testEpisodeNumberExtraction.cpp
    tv_shows/testSeasonNumberExtraction.cpp
    tv_shows/testTvDbId.cpp
    tv_shows/testTvMazeId.cpp
    tv_shows/testEpisodeNumber.cpp
    tv_shows/testSeasonNumber.cpp
    utils/testMath.cpp
    utils/testContainers.cpp
    utils/testContainersHelpers.cpp
    utils/testOptional.cpp
    utils/testMeta.cpp
)

target_link_libraries(
  mediaelch_unit_test PRIVATE libmediaelch libmediaelch_testhelpers
                              Qt${QT_VERSION_MAJOR}::Test
)

generate_coverage_report(mediaelch_unit_test)
catch_discover_tests(mediaelch_unit_test)
mediaelch_post_target_defaults(mediaelch_unit_test)

# Convenience unit test target with color output; does not use CTest
add_custom_target(
  unit_test COMMAND $<TARGET_FILE:mediaelch_unit_test> --use-colour yes
)
