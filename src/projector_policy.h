#ifndef TOOLBOX_PROJECTOR_POLICY_H
#define TOOLBOX_PROJECTOR_POLICY_H

#include <stddef.h>
#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PRJ_TEXT_CCH 256
#define PRJ_ROOM_CCH 64
#define PRJ_KEY_CCH 192
#define PRJ_HOST_CCH 16
#define PRJ_NAME_CCH 64
#define PRJ_INFO_CCH 128
#define PRJ_MAX_DEVICES 8
#define PRJ_MAX_INPUTS 20
#define PRJ_MAX_LAMPS 8
#define PRJ_EDID_BYTES 256

typedef enum PrjMatch {
    PRJ_MATCH_NONE = 0,
    PRJ_MATCH_UNIQUE,
    PRJ_MATCH_AMBIGUOUS,
    PRJ_MATCH_IDENTITY,
    PRJ_MATCH_MANUAL
} PrjMatch;

typedef enum PrjState {
    PRJ_STATE_NOT_TESTED = 0,
    PRJ_STATE_NOT_CONFIGURED,
    PRJ_STATE_UNSUPPORTED,
    PRJ_STATE_FAILED,
    PRJ_STATE_NORMAL,
    PRJ_STATE_WARNING,
    PRJ_STATE_ERROR
} PrjState;

typedef struct PrjInputName {
    int code;
    wchar_t name[PRJ_TEXT_CCH];
} PrjInputName;

typedef struct PrjDevice {
    int enabled;
    int valid;
    int key_valid;
    int host_valid;
    wchar_t room[PRJ_ROOM_CCH];
    wchar_t device_key[PRJ_KEY_CCH];
    wchar_t host[PRJ_HOST_CCH];
    int port;
    PrjInputName inputs[PRJ_MAX_INPUTS];
    int input_count;
    wchar_t notes[PRJ_TEXT_CCH];
} PrjDevice;

typedef struct PrjConfig {
    PrjDevice devices[PRJ_MAX_DEVICES];
    int count;
    int error_count;
    int ignored_sections;
    int loaded_count;
    int valid_room_count;
} PrjConfig;

typedef struct PrjEdidInfo {
    int valid;
    int key_complete;
    wchar_t manufacturer[8];
    unsigned short product_code;
    unsigned int numeric_serial;
    char ascii_serial[40];
    int manufacture_week;
    int year;
    int digital_video;
    int width_cm;
    int height_cm;
    wchar_t candidate_key[PRJ_KEY_CCH];
    wchar_t device_key[PRJ_KEY_CCH];
} PrjEdidInfo;

typedef enum PrjQuery {
    PRJ_Q_POWER = 0,
    PRJ_Q_INPUT,
    PRJ_Q_INPUTS,
    PRJ_Q_ERST,
    PRJ_Q_LAMP,
    PRJ_Q_NAME,
    PRJ_Q_MANUFACTURER,
    PRJ_Q_PRODUCT,
    PRJ_Q_INFO,
    PRJ_Q_CLASS,
    PRJ_Q_COUNT
} PrjQuery;

typedef struct PrjLamp {
    unsigned int hours;
    int lit;
} PrjLamp;

typedef struct PrjPjlStatus {
    PrjState query[PRJ_Q_COUNT];
    int valid_responses;
    int error_responses;
    int power;
    int input;
    int inputs[PRJ_MAX_INPUTS];
    int input_count;
    int erst[6];
    int erst_known;
    PrjLamp lamps[PRJ_MAX_LAMPS];
    int lamp_count;
    char name[PRJ_NAME_CCH];
    char manufacturer[PRJ_INFO_CCH];
    char product[PRJ_INFO_CCH];
    char info[PRJ_INFO_CCH];
    int pj_class;
    char raw_erst[8];
} PrjPjlStatus;

typedef enum PrjPjResult {
    PRJ_PJ_OK = 0,
    PRJ_PJ_ERR1 = 1,
    PRJ_PJ_ERR2 = 2,
    PRJ_PJ_ERR3 = 3,
    PRJ_PJ_ERR4 = 4,
    PRJ_PJ_MALFORMED = -1
} PrjPjResult;

typedef struct PrjPjReply {
    char command[5];
    char parameter[129];
    int error_code;
} PrjPjReply;

void prj_config_init(PrjConfig *config);
int prj_config_parse_ini(const wchar_t *text, PrjConfig *config);
const PrjDevice *prj_config_room(const PrjConfig *config, const wchar_t *room);

int prj_edid_parse(const unsigned char *edid, size_t length, PrjEdidInfo *info);
int prj_match_device(const PrjConfig *config, const PrjEdidInfo *edid,
                     int *device_index);
PrjMatch prj_match_resolve(int unique_matches, int ambiguous,
                           int unregistered);

void prj_pjl_init(PrjPjlStatus *status);
int prj_pjlink_parse_reply(const char *line, PrjPjReply *reply);
int prj_pjlink_parse_reply_n(const char *line, size_t length,
                             PrjPjReply *reply);
int prj_pjlink_reply_matches(const PrjPjReply *reply, const char *command);
PrjPjResult prj_pjl_apply(PrjPjlStatus *status, const PrjPjReply *reply);
int prj_pjl_input_allowed(const PrjPjlStatus *status, int code);
int prj_pjl_max_error(const PrjPjlStatus *status);
const wchar_t *prj_state_text(PrjState state);

int prj_input_write_allowed(PrjMatch match, const PrjPjlStatus *status, int code);
int prj_level_write_allowed(PrjMatch match, int maximum, int value);
int prj_ddc_value_allowed(int maximum, int value);
int prj_ddc_cap_supports(const char *capabilities, unsigned char vcp_code);
int prj_ddc_input_declared(const char *capabilities, int code);
unsigned int prj_time_remaining(unsigned int now, unsigned int deadline);
int prj_time_reached(unsigned int now, unsigned int deadline);

#ifdef __cplusplus
}
#endif

#endif
