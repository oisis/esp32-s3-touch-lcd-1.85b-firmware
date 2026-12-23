// Modified from the Waveshare factory application; see NOTICE.
#include "weather_model.h"
#include "cJSON.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define JSON_LIMIT 16384
#define JSON_DEPTH 16 /* the answers need 3 */
#define LATITUDE_MAX 9000
#define LONGITUDE_MAX 18000

static bool numeric_value(const cJSON *value, double *number)
{
    if (cJSON_IsNumber(value)) *number=value->valuedouble;
    else if (cJSON_IsString(value) && value->valuestring && value->valuestring[0]) {
        char *end;
        *number=strtod(value->valuestring,&end);
        if (end==value->valuestring) return false;
        while (isspace((unsigned char)*end)) ++end;
        if (*end) return false;
    } else return false;
    return isfinite(*number);
}

static bool number_in_range(const cJSON *object, const char *key, double minimum, double maximum, double *number)
{
    return numeric_value(cJSON_GetObjectItemCaseSensitive(object,key),number) && *number>=minimum && *number<=maximum;
}

static bool format_value(const cJSON *object, const char *key, char *out, size_t cap,
                          double minimum, double maximum, int decimals)
{
    double value;
    if (!number_in_range(object,key,minimum,maximum,&value)) {
        snprintf(out,cap,"--"); return false;
    }
    snprintf(out,cap,decimals?"%.1f":"%.0f",value);
    /* A small negative value rounds to "-0.0". */
    if (out[0]=='-' && !out[1+strspn(out+1,"0.")]) memmove(out,out+1,strlen(out));
    return true;
}

/* cJSON uses the stack for every level and stops only at 1000, too late for a task. */
static bool too_deep(const char *json, size_t length)
{
    int depth=0;
    bool in_string=false;
    for (size_t i=0;i<length;++i) {
        const char c=json[i];
        if (in_string) {
            if (c=='\\') ++i;
            else if (c=='"') in_string=false;
        } else if (c=='"') in_string=true;
        else if (c=='[' || c=='{') { if (++depth>JSON_DEPTH) return true; }
        else if (c==']' || c=='}') --depth;
    }
    return false;
}

/* The whole text must be one JSON object. */
static cJSON *parse_object(const char *json, size_t length)
{
    if (!json || !length || length>JSON_LIMIT || memchr(json,0,length) || too_deep(json,length)) return NULL;
    const char *end=NULL;
    cJSON *root=cJSON_ParseWithLengthOpts(json,length,&end,false);
    if (!root) return NULL;
    while (end<json+length && isspace((unsigned char)*end)) ++end;
    if (end==json+length && cJSON_IsObject(root)) return root;
    cJSON_Delete(root);
    return NULL;
}

/* WMO weather interpretation codes, as Open-Meteo sends them. */
static void describe_code(int code, bool night, weather_data_t *out)
{
    static const struct { uint8_t code; ui_text_id_t name; weather_condition_t icon; } known[]={
        {0,TXT_WX_SUNNY,WEATHER_SUNNY},{1,TXT_WX_SUNNY,WEATHER_SUNNY},{2,TXT_WX_CLOUDY,WEATHER_CLOUDY},
        {3,TXT_WX_OVERCAST,WEATHER_OVERCAST},{45,TXT_WX_FOG,WEATHER_FOG},{48,TXT_WX_FOG,WEATHER_FOG},
        {51,TXT_WX_DRIZZLE,WEATHER_RAIN},{53,TXT_WX_DRIZZLE,WEATHER_RAIN},{55,TXT_WX_DRIZZLE,WEATHER_RAIN},
        {56,TXT_WX_FREEZING_RAIN,WEATHER_RAIN},{57,TXT_WX_FREEZING_RAIN,WEATHER_RAIN},
        {61,TXT_WX_LIGHT_RAIN,WEATHER_RAIN},{63,TXT_WX_MODERATE_RAIN,WEATHER_RAIN},{65,TXT_WX_HEAVY_RAIN,WEATHER_RAIN},
        {66,TXT_WX_FREEZING_RAIN,WEATHER_RAIN},{67,TXT_WX_FREEZING_RAIN,WEATHER_RAIN},
        {71,TXT_WX_LIGHT_SNOW,WEATHER_SNOW},{73,TXT_WX_MODERATE_SNOW,WEATHER_SNOW},{75,TXT_WX_HEAVY_SNOW,WEATHER_SNOW},
        {77,TXT_WX_LIGHT_SNOW,WEATHER_SNOW},{80,TXT_WX_SHOWER,WEATHER_RAIN},{81,TXT_WX_SHOWER,WEATHER_RAIN},
        {82,TXT_WX_RAINSTORM,WEATHER_RAIN},{85,TXT_WX_SNOW_SHOWER,WEATHER_SNOW},{86,TXT_WX_SNOW_SHOWER,WEATHER_SNOW},
        {95,TXT_WX_THUNDER,WEATHER_THUNDER},{96,TXT_WX_THUNDER_HAIL,WEATHER_THUNDER},
        {97,TXT_WX_THUNDER,WEATHER_THUNDER},{99,TXT_WX_THUNDER_HAIL,WEATHER_THUNDER}
    };
    ui_text_id_t name=TXT_WX_UNKNOWN;
    out->condition=WEATHER_UNKNOWN;
    for (size_t i=0;i<sizeof(known)/sizeof(known[0]);++i)
        if (known[i].code==code) { name=known[i].name; out->condition=known[i].icon; }
    if (night && out->condition==WEATHER_SUNNY) { name=TXT_WX_CLEAR; out->condition=WEATHER_NIGHT; }
    snprintf(out->weather,sizeof(out->weather),"%s",tr(name));
}

static const char *wind_sector(double degrees)
{
    static const ui_text_id_t sectors[8]={TXT_WIND_N,TXT_WIND_NE,TXT_WIND_E,TXT_WIND_SE,
                                          TXT_WIND_S,TXT_WIND_SW,TXT_WIND_W,TXT_WIND_NW};
    return tr(sectors[(int)((degrees+22.5)/45)%8]);
}

/* "2026-12-23T20:45" becomes "2026-12-23 20:45". */
static void format_time(const cJSON *value, char *out, size_t cap)
{
    static const char pattern[]="dddd-dd-ddTdd:dd";
    const char *time=cJSON_IsString(value)?value->valuestring:NULL;
    bool valid=time && strlen(time)==sizeof(pattern)-1;
    for (size_t i=0;valid && i<sizeof(pattern)-1;++i)
        valid=pattern[i]=='d'?isdigit((unsigned char)time[i])!=0:time[i]==pattern[i];
    if (!valid) { snprintf(out,cap,"--"); return; }
    snprintf(out,cap,"%.10s %s",time,time+11);
}

bool weather_parse_json(const char *json, size_t length, const char *city, weather_data_t *out)
{
    if (!out || !city) return false;
    cJSON *root=parse_object(json,length);
    if (!root) return false;
    bool ok=false;
    const cJSON *now=cJSON_GetObjectItemCaseSensitive(root,"current");
    if (!cJSON_IsObject(now)) goto done;
    weather_data_t candidate={0};
    snprintf(candidate.city,sizeof(candidate.city),"%s",city);
    format_time(cJSON_GetObjectItemCaseSensitive(now,"time"),candidate.date,sizeof(candidate.date));
    double code, is_day, degrees;
    if (!number_in_range(now,"weather_code",0,99,&code) || code!=floor(code)) code=-1;
    const bool night=number_in_range(now,"is_day",0,1,&is_day) && is_day==0;
    describe_code((int)code,night,&candidate);
    bool valid_temp=format_value(now,"temperature_2m",candidate.temp,sizeof(candidate.temp),-100,100,1);
    bool valid_humi=format_value(now,"relative_humidity_2m",candidate.humi,sizeof(candidate.humi),0,100,0);
    bool valid_speed=format_value(now,"wind_speed_10m",candidate.wind_speed,sizeof(candidate.wind_speed),0,1000,1);
    snprintf(candidate.wind_dir,sizeof(candidate.wind_dir),"%s",
             number_in_range(now,"wind_direction_10m",0,360,&degrees)?wind_sector(degrees):"--");
    if (!valid_temp && !valid_humi && !valid_speed) goto done;
    *out=candidate;
    ok=true;
done:
    cJSON_Delete(root);
    return ok;
}

/* Returns the length of the UTF-8 sequence at p, or 0 when it is not a valid one. */
static size_t decode_utf8(const unsigned char *p, uint32_t *code)
{
    static const uint32_t smallest[]={0,0,0x80,0x800,0x10000};
    size_t size=*p<0x80?1:(*p&0xE0)==0xC0?2:(*p&0xF0)==0xE0?3:(*p&0xF8)==0xF0?4:0;
    if (!size) return 0;
    *code=size==1?*p:*p&(0x7F>>size);
    for (size_t i=1;i<size;++i) {
        if ((p[i]&0xC0)!=0x80) return 0;
        *code=*code<<6|(p[i]&0x3F);
    }
    return *code>=smallest[size]?size:0;
}

/* The letters of scripts/gen_fonts.sh. */
static bool in_ui_fonts(uint32_t code)
{
    static const struct { uint16_t first, last; } ranges[]={
        {0x20,0x7E},{0xA1,0xA1},{0xAB,0xAB},{0xBB,0xBB},{0xBF,0xBF},{0xC0,0xFF},{0x104,0x107},{0x118,0x119},
        {0x141,0x144},{0x152,0x153},{0x15A,0x15B},{0x178,0x17C}
    };
    for (size_t i=0;i<sizeof(ranges)/sizeof(ranges[0]);++i)
        if (code>=ranges[i].first && code<=ranges[i].last) return true;
    return false;
}

/* The ASCII letter for a letter the fonts do not have, or '?'. */
static char base_letter(uint32_t code)
{
    /* U+0100 to U+017F, one letter each. */
    static const char latin_a[]=
        "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlLlLlNnNnNnnNn"
        "OoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
    _Static_assert(sizeof(latin_a)==0x80+1,"one letter for each of U+0100 to U+017F");
    if (code>=0x100 && code<=0x17F) return latin_a[code-0x100];
    if (code>=0x218 && code<=0x21B) return "SsTt"[code-0x218];
    return '?';
}

/* Appends server text using only characters the screen can show. Stops at the last whole
 * character that fits. */
static void append_shown(char *out, size_t capacity, const char *text)
{
    size_t length=strlen(out);
    const unsigned char *p=(const unsigned char *)text;
    while (*p) {
        uint32_t code=0;
        size_t size=decode_utf8(p,&code);
        const unsigned char *source=p;
        p+=size?size:1;
        const bool control=size && (code<0x20 || (code>=0x7F && code<=0x9F));
        const bool combining_mark=size && code>=0x300 && code<=0x36F;
        if (control || combining_mark) continue;
        const bool shown=size && in_ui_fonts(code);
        const char fallback=size?base_letter(code):'?';
        const size_t count=shown?size:1;
        if (length+count>=capacity) break;
        if (shown) memcpy(out+length,source,size);
        else out[length]=fallback;
        length+=count;
        out[length]=0;
    }
}

static const char *string_value(const cJSON *object, const char *key)
{
    const cJSON *value=cJSON_GetObjectItemCaseSensitive(object,key);
    return cJSON_IsString(value) && value->valuestring?value->valuestring:"";
}

static bool parse_place(const cJSON *result, weather_place_t *place)
{
    double latitude, longitude;
    if (!number_in_range(result,"latitude",LATITUDE_MAX/-100.0,LATITUDE_MAX/100.0,&latitude) ||
        !number_in_range(result,"longitude",LONGITUDE_MAX/-100.0,LONGITUDE_MAX/100.0,&longitude)) return false;
    *place=(weather_place_t){.latitude=(int16_t)lround(latitude*100),.longitude=(int16_t)lround(longitude*100)};
    append_shown(place->name,sizeof(place->name),string_value(result,"name"));
    append_shown(place->area,sizeof(place->area),string_value(result,"admin1"));
    const char *country=string_value(result,"country");
    if (place->area[0] && country[0]) append_shown(place->area,sizeof(place->area),", ");
    append_shown(place->area,sizeof(place->area),country);
    return place->name[0]!=0;
}

int weather_parse_places(const char *json, size_t length, weather_place_t places[WEATHER_PLACES_MAX])
{
    if (!places) return -1;
    cJSON *root=parse_object(json,length);
    if (!root) return -1;
    int count=0;
    const cJSON *results=cJSON_GetObjectItemCaseSensitive(root,"results");
    if (cJSON_GetObjectItemCaseSensitive(root,"error") || (results && !cJSON_IsArray(results))) count=-1;
    else {
        const cJSON *result;
        cJSON_ArrayForEach(result,results) {
            if (count==WEATHER_PLACES_MAX) break;
            if (parse_place(result,&places[count])) ++count;
        }
    }
    cJSON_Delete(root);
    return count;
}

bool weather_place_valid(const weather_place_t *place)
{
    return place && place->name[0] && memchr(place->name,0,sizeof(place->name)) &&
           memchr(place->area,0,sizeof(place->area)) &&
           abs(place->latitude)<=LATITUDE_MAX && abs(place->longitude)<=LONGITUDE_MAX;
}

static bool append(char **cursor, size_t *remaining, const char *text, bool encode)
{
    static const char hex[]="0123456789ABCDEF";
    for (const unsigned char *p=(const unsigned char *)text;*p;++p) {
        bool plain=(*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||strchr("-._~",*p);
        size_t count=encode&&!plain?3:1;
        if (*remaining<=count) return false;
        if (count==3) { *(*cursor)++='%'; *(*cursor)++=hex[*p>>4]; *(*cursor)++=hex[*p&15]; }
        else *(*cursor)++=(char)*p;
        *remaining-=count;
    }
    **cursor=0;
    return true;
}

/* Integer arithmetic keeps the sign of values such as -0.12. */
static void format_degrees(char *out, size_t cap, int hundredths)
{
    snprintf(out,cap,"%s%d.%02d",hundredths<0?"-":"",abs(hundredths)/100,abs(hundredths)%100);
}

bool weather_forecast_url(char *out, size_t capacity, const weather_place_t *place)
{
    if (!out || !capacity) return false;
    out[0]=0;
    if (!weather_place_valid(place)) return false;
    char latitude[8], longitude[8];
    format_degrees(latitude,sizeof(latitude),place->latitude);
    format_degrees(longitude,sizeof(longitude),place->longitude);
    int length=snprintf(out,capacity,
        "https://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s"
        "&current=temperature_2m,relative_humidity_2m,weather_code,is_day,wind_speed_10m,wind_direction_10m"
        "&wind_speed_unit=ms&timezone=auto",latitude,longitude);
    if (length<0 || (size_t)length>=capacity) { out[0]=0; return false; }
    return true;
}

bool weather_search_url(char *out, size_t capacity, const char *query, ui_lang_t language)
{
    static const char *const languages[UI_LANG_COUNT]={
        [UI_LANG_PL]="pl",[UI_LANG_EN]="en",[UI_LANG_ES]="es",[UI_LANG_FR]="fr",[UI_LANG_DE]="de",[UI_LANG_PT]="pt"
    };
    if (!out || !capacity) return false;
    out[0]=0;
    if (!query || !*query || (unsigned)language>=UI_LANG_COUNT) return false;
    char *cursor=out; size_t remaining=capacity;
    bool ok=append(&cursor,&remaining,"https://geocoding-api.open-meteo.com/v1/search?name=",false) &&
            append(&cursor,&remaining,query,true) && append(&cursor,&remaining,"&count=5&language=",false) &&
            append(&cursor,&remaining,languages[language],false) && append(&cursor,&remaining,"&format=json",false);
    if (!ok) out[0]=0;
    return ok;
}
