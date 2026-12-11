#include <stdlib.h>
#include <string.h>
#include "b_cas_card.h"

static void release_card(void *card) { free(card); }
static int init_card(void *card) { (void)card; return 0; }
static int init_status(void *card, B_CAS_INIT_STATUS *status) {
    (void)card;
    memset(status, 0, sizeof(*status));
    status->ca_system_id = 5;
    status->bcas_card_id = 0x010203040506LL;
    return 0;
}
static int card_id(void *card, B_CAS_ID *ids) {
    static int64_t id = 0x010203040506LL;
    (void)card;
    ids->data = &id;
    ids->count = 1;
    return 0;
}
static int power(void *card, B_CAS_PWR_ON_CTRL_INFO *info) {
    (void)card;
    info->data = NULL;
    info->count = 0;
    return 0;
}
static int ecm(void *card, B_CAS_ECM_RESULT *result, uint8_t *data, int len) {
    (void)card; (void)data; (void)len;
    memset(result, 0, sizeof(*result));
    result->return_code = 0x0800;
    return 0;
}
static int emm(void *card, uint8_t *data, int len) { (void)card; (void)data; (void)len; return 0; }
static int decode(void *card, const uint8_t *id, uint8_t protocol, uint8_t broadcaster,
                  uint8_t control, const uint8_t *src, int len, uint8_t *dst, int *dst_len) {
    (void)card; (void)id; (void)protocol; (void)broadcaster; (void)control;
    if (*dst_len < len) return -1;
    memcpy(dst, src, len);
    *dst_len = len;
    return 0;
}

B_CAS_CARD *create_fixture_b_cas_card(void) {
    B_CAS_CARD *card = calloc(1, sizeof(*card));
    if (!card) return NULL;
    card->release = release_card;
    card->init = init_card;
    card->get_init_status = init_status;
    card->get_id = card_id;
    card->get_pwr_on_ctrl = power;
    card->proc_ecm = ecm;
    card->proc_emm = emm;
    card->proc_emm_message = decode;
    return card;
}
