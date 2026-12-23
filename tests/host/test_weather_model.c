#include "check.h"
#include "weather_model.h"
#include <string.h>

static const weather_place_t WARSAW = {"Warsaw", "", 5223, 2101};

static void place_validation(void)
{
    CHECK(weather_place_valid(&WARSAW));
    CHECK(!weather_place_valid(NULL));
    weather_place_t place = WARSAW;
    place.name[0] = 0;
    CHECK(!weather_place_valid(&place));
    place = WARSAW;
    memset(place.name, 'a', sizeof(place.name));
    CHECK(!weather_place_valid(&place));
    place = WARSAW;
    memset(place.area, 'a', sizeof(place.area));
    CHECK(!weather_place_valid(&place));
    place = WARSAW;
    place.latitude = 9001;
    CHECK(!weather_place_valid(&place));
    place.latitude = -9000;
    place.longitude = 18000;
    CHECK(weather_place_valid(&place));
    place.longitude = -18001;
    CHECK(!weather_place_valid(&place));
}

static void forecast_url(void)
{
    char url[512];
    CHECK(weather_forecast_url(url, sizeof(url), &WARSAW));
    CHECK(!strcmp(url, "https://api.open-meteo.com/v1/forecast?latitude=52.23&longitude=21.01"
                       "&current=temperature_2m,relative_humidity_2m,weather_code,is_day,wind_speed_10m,"
                       "wind_direction_10m&wind_speed_unit=ms&timezone=auto"));
    weather_place_t place = {"x", "", -12, -7005};
    CHECK(weather_forecast_url(url, sizeof(url), &place));
    CHECK(strstr(url, "?latitude=-0.12&longitude=-70.05&"));
    place.latitude = -9000;
    place.longitude = 5;
    CHECK(weather_forecast_url(url, sizeof(url), &place));
    CHECK(strstr(url, "?latitude=-90.00&longitude=0.05&"));
    CHECK(!weather_forecast_url(url, 40, &WARSAW) && !url[0]);
    place.latitude = 9100;
    CHECK(!weather_forecast_url(url, sizeof(url), &place) && !url[0]);
}

static void search_url(void)
{
    char url[512];
    CHECK(weather_search_url(url, sizeof(url), "New York", UI_LANG_EN));
    CHECK(!strcmp(url, "https://geocoding-api.open-meteo.com/v1/search?name=New%20York&count=5&language=en&format=json"));
    CHECK(weather_search_url(url, sizeof(url), "a&b=c#%\xC5\x81", UI_LANG_PL));
    CHECK(strstr(url, "?name=a%26b%3Dc%23%25%C5%81&count=5&language=pl&"));
    static const char *const codes[UI_LANG_COUNT] = {"pl", "en", "es", "fr", "de", "pt"};
    for (int lang = 0; lang < UI_LANG_COUNT; ++lang) {
        char expected[32];
        snprintf(expected, sizeof(expected), "&language=%s&", codes[lang]);
        CHECK(weather_search_url(url, sizeof(url), "x", (ui_lang_t)lang) && strstr(url, expected));
    }
    CHECK(!weather_search_url(url, sizeof(url), "", UI_LANG_EN) && !url[0]);
    CHECK(!weather_search_url(url, sizeof(url), "x", UI_LANG_COUNT));
    CHECK(!weather_search_url(url, 70, "Warsaw", UI_LANG_EN) && !url[0]);
    /* Every size too small fails; the first that fits gives the whole URL. */
    char whole[512];
    CHECK(weather_search_url(whole, sizeof(whole), "a b", UI_LANG_EN));
    for (size_t size = 1; size <= strlen(whole); ++size) {
        CHECK(!weather_search_url(url, size, "a b", UI_LANG_EN) && !url[0]);
    }
    CHECK(weather_search_url(url, strlen(whole) + 1, "a b", UI_LANG_EN) && !strcmp(url, whole));
}

/* A forecast answer with the given members of "current". */
static bool parse_current(const char *members, weather_data_t *data)
{
    char json[1024];
    snprintf(json, sizeof(json), "{\"latitude\":52.23,\"current\":{%s}}", members);
    memset(data, 0, sizeof(*data));
    return weather_parse_json(json, strlen(json), "City", data);
}

static void forecast_answer(void)
{
    static const char example[] =
        "{\"latitude\":52.23,\"utc_offset_seconds\":3600,\"timezone\":\"Europe/Warsaw\",\"current\":"
        "{\"time\":\"2026-12-23T20:45\",\"interval\":900,\"temperature_2m\":3.9,\"relative_humidity_2m\":92,"
        "\"weather_code\":3,\"is_day\":0,\"wind_speed_10m\":3.00,\"wind_direction_10m\":258}}\n";
    weather_data_t data;
    CHECK(weather_parse_json(example, strlen(example), "Warsaw", &data));
    CHECK(!strcmp(data.city, "Warsaw") && !strcmp(data.date, "2026-12-23 20:45"));
    CHECK(!strcmp(data.temp, "3.9") && !strcmp(data.humi, "92") && !strcmp(data.wind_speed, "3.0"));
    CHECK(!strcmp(data.wind_dir, "W") && !strcmp(data.weather, "Overcast"));
    CHECK(data.condition == WEATHER_OVERCAST);

    CHECK(parse_current("\"temperature_2m\":-0.04,\"relative_humidity_2m\":-0.0", &data));
    CHECK(!strcmp(data.temp, "0.0") && !strcmp(data.humi, "0"));
    CHECK(parse_current("\"temperature_2m\":-0.06,\"wind_speed_10m\":-0.0", &data));
    CHECK(!strcmp(data.temp, "-0.1") && !strcmp(data.wind_speed, "0.0"));
    CHECK(!strcmp(data.date, "--") && !strcmp(data.wind_dir, "--") && !strcmp(data.humi, "--"));
    CHECK(data.condition == WEATHER_UNKNOWN && !strcmp(data.weather, "Unknown"));

    CHECK(parse_current("\"temperature_2m\":101,\"relative_humidity_2m\":101,\"wind_speed_10m\":1", &data));
    CHECK(!strcmp(data.temp, "--") && !strcmp(data.humi, "--") && !strcmp(data.wind_speed, "1.0"));
    CHECK(parse_current("\"temperature_2m\":\"warm\",\"relative_humidity_2m\":null,\"wind_speed_10m\":2,"
                        "\"wind_direction_10m\":361,\"weather_code\":\"x\",\"time\":\"2026-12-23 20:45\"", &data));
    CHECK(!strcmp(data.temp, "--") && !strcmp(data.wind_dir, "--") && !strcmp(data.date, "--"));
    CHECK(parse_current("\"temperature_2m\":1,\"time\":\"2026-12-2xT20:45\",\"weather_code\":2.5", &data));
    CHECK(!strcmp(data.date, "--") && data.condition == WEATHER_UNKNOWN);
    CHECK(parse_current("\"temperature_2m\":1,\"time\":\"2026-12-23T20:45:00.000000\",\"weather_code\":1e99", &data));
    CHECK(!strcmp(data.date, "--") && data.condition == WEATHER_UNKNOWN);
}

static void weather_codes(void)
{
    static const struct { int code; const char *name; weather_condition_t icon; } known[] = {
        {0, "Sunny", WEATHER_SUNNY}, {1, "Sunny", WEATHER_SUNNY}, {2, "Cloudy", WEATHER_CLOUDY},
        {3, "Overcast", WEATHER_OVERCAST}, {45, "Fog", WEATHER_FOG}, {48, "Fog", WEATHER_FOG},
        {51, "Drizzle", WEATHER_RAIN}, {53, "Drizzle", WEATHER_RAIN}, {55, "Drizzle", WEATHER_RAIN},
        {56, "Freezing Rain", WEATHER_RAIN}, {57, "Freezing Rain", WEATHER_RAIN},
        {61, "Light Rain", WEATHER_RAIN}, {63, "Moderate Rain", WEATHER_RAIN}, {65, "Heavy Rain", WEATHER_RAIN},
        {66, "Freezing Rain", WEATHER_RAIN}, {67, "Freezing Rain", WEATHER_RAIN},
        {71, "Light Snow", WEATHER_SNOW}, {73, "Moderate Snow", WEATHER_SNOW}, {75, "Heavy Snow", WEATHER_SNOW},
        {77, "Light Snow", WEATHER_SNOW}, {80, "Shower", WEATHER_RAIN}, {81, "Shower", WEATHER_RAIN},
        {82, "Rainstorm", WEATHER_RAIN}, {85, "Snow Shower", WEATHER_SNOW}, {86, "Snow Shower", WEATHER_SNOW},
        {95, "Thunderstorms", WEATHER_THUNDER}, {96, "Storm with Hail", WEATHER_THUNDER},
        {97, "Thunderstorms", WEATHER_THUNDER}, {99, "Storm with Hail", WEATHER_THUNDER},
    };
    const size_t count = sizeof(known) / sizeof(known[0]);
    for (int code = -1; code <= 100; ++code) {
        for (int is_day = 0; is_day <= 1; ++is_day) {
            const char *name = "Unknown";
            weather_condition_t icon = WEATHER_UNKNOWN;
            for (size_t i = 0; i < count; ++i) {
                if (known[i].code == code) { name = known[i].name; icon = known[i].icon; }
            }
            if (!is_day && (code == 0 || code == 1)) { name = "Clear"; icon = WEATHER_NIGHT; }
            char members[96];
            snprintf(members, sizeof(members), "\"temperature_2m\":1,\"weather_code\":%d,\"is_day\":%d", code, is_day);
            weather_data_t data;
            CHECK(parse_current(members, &data));
            CHECK(!strcmp(data.weather, name) && data.condition == icon);
        }
    }
    weather_data_t data;
    CHECK(parse_current("\"temperature_2m\":1,\"weather_code\":0", &data));
    CHECK(data.condition == WEATHER_SUNNY); /* without is_day */
}

/* No translation of a condition is cut by weather_data_t. */
static void names_fit(void)
{
    static const ui_text_id_t names[] = {
        TXT_WX_SUNNY, TXT_WX_CLEAR, TXT_WX_CLOUDY, TXT_WX_OVERCAST, TXT_WX_DRIZZLE, TXT_WX_FREEZING_RAIN,
        TXT_WX_LIGHT_RAIN, TXT_WX_MODERATE_RAIN, TXT_WX_HEAVY_RAIN, TXT_WX_RAINSTORM, TXT_WX_SHOWER,
        TXT_WX_FOG, TXT_WX_LIGHT_SNOW, TXT_WX_MODERATE_SNOW, TXT_WX_HEAVY_SNOW, TXT_WX_SNOW_SHOWER,
        TXT_WX_THUNDER, TXT_WX_THUNDER_HAIL, TXT_WX_UNKNOWN,
    };
    for (int lang = 0; lang < UI_LANG_COUNT; ++lang) {
        for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
            CHECK(strlen(ui_text_in((ui_lang_t)lang, names[i])) < sizeof(((weather_data_t *)0)->weather));
        }
        /* The keyboard keeps 23 bytes of the caption of its confirm key. */
        CHECK(strlen(ui_text_in((ui_lang_t)lang, TXT_WEATHER_SEARCH)) < 24);
    }
}

static void wind_sectors(void)
{
    static const struct { double degrees; const char *name; } expected[] = {
        {0, "N"},      {22.4, "N"},  {22.5, "NE"},  {67.4, "NE"},  {67.5, "E"},   {112.4, "E"},
        {112.5, "SE"}, {157.4, "SE"}, {157.5, "S"}, {202.4, "S"},  {202.5, "SW"}, {247.4, "SW"},
        {247.5, "W"},  {292.4, "W"}, {292.5, "NW"}, {337.4, "NW"}, {337.5, "N"},  {360, "N"},
        {-1, "--"},    {360.1, "--"},
    };
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i) {
        char members[96];
        snprintf(members, sizeof(members), "\"temperature_2m\":1,\"wind_direction_10m\":%.1f", expected[i].degrees);
        weather_data_t data;
        CHECK(parse_current(members, &data));
        CHECK(!strcmp(data.wind_dir, expected[i].name));
    }
}

static void broken_forecasts(void)
{
    static const char *const bad[] = {
        "", "null", "[]", "1", "{", "{}", "{\"current\":[]}", "{\"current\":{}}",
        "{\"current\":{\"weather_code\":1}}", "{\"current\":{\"temperature_2m\":1}} x",
        "{\"current\":{\"temperature_2m\":1}}{}", "{\"error\":true,\"reason\":\"no\"}",
        "{\"current\":{\"temperature_2m\":1e999}}", "{\"current\":{\"temperature_2m\":\"nan\"}}",
        "<html>503</html>",
    };
    weather_data_t data = {.city = "kept"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
        CHECK(!weather_parse_json(bad[i], strlen(bad[i]), "City", &data));
    }
    CHECK(!strcmp(data.city, "kept"));
    static const char good[] = "{\"current\":{\"temperature_2m\":1}}";
    CHECK(weather_parse_json(good, strlen(good), "City", &data));
    CHECK(!weather_parse_json(good, sizeof(good), "City", &data)); /* embedded NUL */
    CHECK(!weather_parse_json(good, strlen(good) - 1, "City", &data));
    CHECK(!weather_parse_json(NULL, 3, "City", &data));
    CHECK(!weather_parse_json(good, strlen(good), NULL, &data));
    static char large[16386];
    memset(large, ' ', sizeof(large));
    memcpy(large, good, strlen(good));
    CHECK(weather_parse_json(large, 16384, "City", &data));
    CHECK(!weather_parse_json(large, 16385, "City", &data));
}

static int parse_places(const char *json, weather_place_t places[WEATHER_PLACES_MAX])
{
    return weather_parse_places(json, strlen(json), places);
}

/* The name the screen gets for a server text. */
static const char *shown_name(const char *name)
{
    static weather_place_t places[WEATHER_PLACES_MAX];
    char json[1024];
    snprintf(json, sizeof(json), "{\"results\":[{\"name\":\"%s\",\"latitude\":1,\"longitude\":2}]}", name);
    return parse_places(json, places) == 1 ? places[0].name : "";
}

static void places_answer(void)
{
    weather_place_t places[WEATHER_PLACES_MAX];
    CHECK(parse_places("{\"generationtime_ms\":0.1}", places) == 0);
    CHECK(parse_places("{\"results\":[]}", places) == 0);
    CHECK(parse_places("{\"results\":[{\"name\":\"Warsaw\",\"admin1\":\"Mazovia\",\"country\":\"Poland\","
                       "\"latitude\":52.22977,\"longitude\":21.01178},"
                       "{\"name\":\"Quito\",\"country\":\"Ecuador\",\"latitude\":-0.22985,\"longitude\":-78.52495},"
                       "{\"name\":\"A\",\"admin1\":\"B\",\"latitude\":90,\"longitude\":-180},"
                       "{\"name\":\"C\",\"latitude\":-90,\"longitude\":180}]}", places) == 4);
    CHECK(!strcmp(places[0].name, "Warsaw") && !strcmp(places[0].area, "Mazovia, Poland"));
    CHECK(places[0].latitude == 5223 && places[0].longitude == 2101);
    CHECK(!strcmp(places[1].area, "Ecuador") && places[1].latitude == -23 && places[1].longitude == -7852);
    CHECK(!strcmp(places[2].area, "B") && places[2].latitude == 9000 && places[2].longitude == -18000);
    CHECK(!places[3].area[0] && places[3].longitude == 18000);
    for (int i = 0; i < 4; ++i) CHECK(weather_place_valid(&places[i]));

    /* Results without a name or coordinates on the globe are skipped. */
    CHECK(parse_places("{\"results\":[{\"name\":\"a\",\"latitude\":90.1,\"longitude\":0},"
                       "{\"name\":\"b\",\"latitude\":0,\"longitude\":-180.1},{\"name\":\"c\",\"latitude\":0},"
                       "{\"name\":\"d\",\"latitude\":\"x\",\"longitude\":0},{\"latitude\":0,\"longitude\":0},"
                       "{\"name\":7,\"latitude\":0,\"longitude\":0},null,3,"
                       "{\"name\":\"ok\",\"latitude\":0,\"longitude\":0}]}", places) == 1);
    CHECK(!strcmp(places[0].name, "ok"));
#define ONE "{\"name\":\"n\",\"latitude\":0,\"longitude\":0}"
    CHECK(parse_places("{\"results\":[" ONE "," ONE "," ONE "," ONE "," ONE "," ONE "," ONE "]}", places) == 5);

    CHECK(parse_places("", places) == -1);
    CHECK(parse_places("[]", places) == -1);
    CHECK(parse_places("{\"results\":{}}", places) == -1);
    CHECK(parse_places("{\"results\":3}", places) == -1);
    CHECK(parse_places("{\"results\":[]}]", places) == -1);
    CHECK(parse_places("{\"results\":[" ONE, places) == -1);
    CHECK(parse_places("{\"error\":true,\"reason\":\"no\"}", places) == -1);
    CHECK(weather_parse_places("{}", 3, places) == -1);
}

static void server_text_is_folded(void)
{
    /* Letters of the fonts stay. */
    CHECK(!strcmp(shown_name("\xC5\x81\xC3\xB3\x64\xC5\xBA \xC5\x92uvre \xC3\x9F"),
                  "\xC5\x81\xC3\xB3\x64\xC5\xBA \xC5\x92uvre \xC3\x9F"));
    /* Czech, Romanian, Turkish and Hungarian letters fall back to ASCII: Č ř ů Ș ț İ ő ſ */
    CHECK(!strcmp(shown_name("\xC4\x8C\xC5\x99\xC5\xAF \xC8\x98\xC8\x9B \xC4\xB0 \xC5\x91\xC5\xBF"), "Cru St I os"));
    CHECK(!strcmp(shown_name("\xC4\x80\xC5\xBE\xC4\x91"), "Azd"));
    /* A decomposed letter loses its mark. */
    CHECK(!strcmp(shown_name("Zu\xCC\x88rich"), "Zurich"));
    /* Other scripts, four-byte characters and direction overrides. */
    CHECK(!strcmp(shown_name("\xD0\x9C \xE4\xBA\xAC \xF0\x9F\x98\x80 \xE2\x80\xAE!"), "? ? ? ?!"));
    /* Control characters are dropped. */
    CHECK(!strcmp(shown_name("a\\nb\\tc\\u001bd\\u007fe\\u0085f"), "abcdef"));
    /* Bytes that are not UTF-8: a lone continuation, a cut sequence and an overlong one. */
    CHECK(!strcmp(shown_name("a\x80z\xC3" "b\xC0\xAF"), "a?z?b??"));
    CHECK(!strcmp(shown_name("\xC3"), "?"));
    CHECK(shown_name("\\u0001")[0] == 0);
}

static void long_names_end_at_a_character(void)
{
    char name[128] = "a";
    for (int i = 0; i < 40; ++i) strcat(name, "\xC3\xB3"); /* 81 bytes */
    const char *shown = shown_name(name);
    CHECK(strlen(shown) == 47 && !strncmp(shown, name, 47));
    char even[128] = "";
    for (int i = 0; i < 40; ++i) strcat(even, "\xC3\xB3");
    shown = shown_name(even);
    CHECK(strlen(shown) == 46 && !strncmp(shown, even, 46));

    char json[1024];
    snprintf(json, sizeof(json), "{\"results\":[{\"name\":\"n\",\"admin1\":\"%s\",\"country\":\"Poland\","
                                 "\"latitude\":0,\"longitude\":0}]}", name);
    weather_place_t places[WEATHER_PLACES_MAX];
    CHECK(parse_places(json, places) == 1);
    CHECK(strlen(places[0].area) == 63 && !strncmp(places[0].area, name, 63));
}

/* {"current":{...},"x":[[[ ... ]]]} with a given number of brackets; text puts them into a string. */
static bool parses_nested(int brackets, bool text)
{
    static char json[4096];
    weather_data_t data;
    size_t length = (size_t)snprintf(json, sizeof(json), "{\"current\":{\"temperature_2m\":1},\"x\":%s", text ? "\"\\\"" : "");
    for (int i = 0; i < brackets; ++i) json[length++] = '[';
    if (text) json[length++] = '"';
    else for (int i = 0; i < brackets; ++i) json[length++] = ']';
    json[length++] = '}';
    return weather_parse_json(json, length, "Warsaw", &data);
}

static void test_nesting(void)
{
    CHECK(parses_nested(15, false));
    CHECK(!parses_nested(16, false));
    CHECK(!parses_nested(1500, false));
    CHECK(parses_nested(1500, true)); /* brackets in a string, after an escaped quote */
}

int main(void)
{
    test_nesting();
    ui_lang_set(UI_LANG_EN);
    place_validation();
    forecast_url();
    search_url();
    forecast_answer();
    weather_codes();
    names_fit();
    wind_sectors();
    broken_forecasts();
    places_answer();
    server_text_is_folded();
    long_names_end_at_a_character();
    puts("weather_model: OK");
    return 0;
}
