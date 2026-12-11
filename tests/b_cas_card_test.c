/* Scripted PC/SC boundary tests: no reader or subscription is required. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCardEstablishContext test_establish
#define SCardReleaseContext test_release
#define SCardListReaders test_readers
#define SCardConnect test_connect
#define SCardDisconnect test_disconnect
#define SCardTransmit test_transmit
#include "../aribb25/b_cas_card.c"

#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); \
} } while (0)

static int acas_only;
static int transmissions;
static int init_bcas, init_acas;
static int id_count = 20, power_count = 20;
static int emm_length = 8, emm_code = 0x2100, emm_sw = 0x9000;
static int ecm_sw = 0x9000;
static unsigned char last_command[261];
static DWORD last_length;

LONG test_establish(DWORD scope, const void *a, const void *b, SCARDCONTEXT *ctx) {
    (void)scope; (void)a; (void)b; *ctx = 1; return SCARD_S_SUCCESS;
}
LONG test_release(SCARDCONTEXT ctx) { (void)ctx; return SCARD_S_SUCCESS; }
LONG test_readers(SCARDCONTEXT ctx, LPCTSTR groups, LPTSTR readers, DWORD *length) {
    /* First reader fails, exercising preservation of a nonzero reader offset. */
    static const char names[] = "bad\0good\0";
    (void)ctx; (void)groups;
    if (readers) { CHECK(*length >= sizeof(names)); memcpy(readers, names, sizeof(names)); }
    *length = sizeof(names); return SCARD_S_SUCCESS;
}
LONG test_connect(SCARDCONTEXT ctx, LPCTSTR reader, DWORD share, DWORD protocols,
                  SCARDHANDLE *card, DWORD *protocol) {
    (void)ctx; (void)share; (void)protocols;
    if (!strcmp(reader, "bad")) return -1;
    CHECK(!strcmp(reader, "good"));
    *card = 1; *protocol = SCARD_PROTOCOL_T1; return SCARD_S_SUCCESS;
}
LONG test_disconnect(SCARDHANDLE card, DWORD disposition) {
    (void)card; (void)disposition; return SCARD_S_SUCCESS;
}
LONG test_transmit(SCARDHANDLE card, const SCARD_IO_REQUEST *send_pci,
                   const unsigned char *command, DWORD length,
                   SCARD_IO_REQUEST *receive_pci, unsigned char *response, DWORD *size) {
    DWORD n = 0;
    (void)card; (void)send_pci; (void)receive_pci;
    ++transmissions;
    CHECK(length <= sizeof(last_command));
    memcpy(last_command, command, length); last_length = length;
    CHECK(*size >= 256); memset(response, 0, *size);
    switch (command[1]) {
    case 0x30:
        if (command[3] == 0) ++init_bcas; else ++init_acas;
        if (acas_only && command[3] == 0) return -1;
        CHECK(command[3] == (acas_only ? 2 : 0));
        n = 58; response[4] = 0x21; response[6] = 0; response[7] = 5; response[15] = 8;
        break;
    case 0x32:
        CHECK(command[3] == (acas_only ? 1 : 0));
        n = 9 + 10 * id_count; response[4] = 0x21; response[6] = id_count;
        for (int i = 0; i < id_count; ++i) response[7 + 10*i + 7] = i + 1;
        break;
    case 0x80:
        CHECK(command[3] == (acas_only ? 1 : 0));
        CHECK(command[5] < power_count);
        n = 20; response[4] = 0x21; response[6] = command[5];
        response[7] = power_count - 1; response[8] = command[5] + 1;
        response[9] = 0xea; response[10] = 0x60; response[12] = 1;
        break;
    case 0x34:
        CHECK(command[3] == (acas_only ? 2 : 0));
        CHECK(length == (DWORD)command[4] + 6);
        n = 25; response[4] = 8; memset(response+6, 0x5a, 16);
        response[23] = ecm_sw >> 8; response[24] = ecm_sw;
        break;
    case 0x36:
        CHECK(command[3] == (acas_only ? 1 : 0));
        CHECK(length == (DWORD)command[4] + 6);
        n = emm_length; response[4] = emm_code >> 8; response[5] = emm_code;
        response[6] = emm_sw >> 8; response[7] = emm_sw;
        break;
    case 0x38:
        CHECK(command[3] == (acas_only ? 1 : 0));
        CHECK(length == (DWORD)command[4] + 6 && command[4] <= 17);
        n = 8 + command[4] - 9;
        response[4] = 0x21;
        memcpy(response + 6, command + 14, command[4] - 9);
        response[n - 2] = 0x90;
        break;
    default: CHECK(0);
    }
    CHECK(n <= *size); *size = n; return SCARD_S_SUCCESS;
}

int main(void) {
    B_CAS_CARD *card = create_b_cas_card();
    B_CAS_ID ids;
    B_CAS_PWR_ON_CTRL_INFO power;
    B_CAS_ECM_RESULT ecm;
    unsigned char payload[255];
    memset(payload, 0xa5, sizeof(payload));
    CHECK(card);
    CHECK(card->get_pwr_on_ctrl(card, NULL) == B_CAS_CARD_ERROR_INVALID_PARAMETER);
    CHECK(override_card_reader_name_pattern(NULL) == -1);
    acas_only = 1;
    CHECK(card->init(card) == 0);
    CHECK(init_bcas == 1 && init_acas == 1);
    CHECK(card->get_id(card, &ids) == 0 && ids.count == 20);
    for (int i = 0; i < ids.count; ++i) CHECK(ids.data[i] == i+1);
    CHECK(card->get_pwr_on_ctrl(card, &power) == 0 && power.count == 20);
    for (int i = 0; i < power.count; ++i) CHECK(power.data[i].broadcaster_group_id == i+1);
    for (int i = 0; i < 20; ++i) CHECK(private_data(card)->id.data[i] == i+1);
    /* Growing IDs again must retain power metadata and the current response. */
    id_count = 30;
    CHECK(card->get_id(card, &ids) == 0 && ids.count == 30);
    CHECK(private_data(card)->pwc.count == 20);
    CHECK(private_data(card)->pwc.data[19].broadcaster_group_id == 20);
    CHECK(!strcmp(private_data(card)->reader, "good"));
    CHECK(card->proc_ecm(card, &ecm, payload, 255) == 0);
    CHECK(last_length == 261 && last_command[4] == 255 && last_command[260] == 0);
    CHECK(ecm.return_code == 0x0800 && ecm.scramble_key[15] == 0x5a);
    ecm_sw = 0x6400;
    CHECK(card->proc_ecm(card, &ecm, payload, 1) == B_CAS_CARD_ERROR_TRANSMIT_FAILED);
    ecm_sw = 0x6581;
    CHECK(card->proc_ecm(card, &ecm, payload, 1) == B_CAS_CARD_ERROR_TRANSMIT_FAILED);
    ecm_sw = 0x9000;
    CHECK(card->proc_emm(card, payload, 255) == 0);
    unsigned char decoded[32], id[6] = {1, 2, 3, 4, 5, 6};
    int decoded_length = sizeof(decoded);
    CHECK(card->proc_emm_message(card, id, 1, 2, 2, payload, 19, decoded, &decoded_length) == 0);
    CHECK(decoded_length == 19 && !memcmp(decoded, payload, 19));
    int before = transmissions;
    const int invalid_lengths[] = {-1, 0, 256, 4096, 2147483647};
    for (unsigned i = 0; i < sizeof(invalid_lengths)/sizeof(invalid_lengths[0]); ++i) {
        CHECK(card->proc_ecm(card, &ecm, payload, invalid_lengths[i]) == B_CAS_CARD_ERROR_INVALID_PARAMETER);
        CHECK(card->proc_emm(card, payload, invalid_lengths[i]) == B_CAS_CARD_ERROR_INVALID_PARAMETER);
    }
    CHECK(transmissions == before);
    emm_length = 6;
    CHECK(card->proc_emm(card, payload, 1) == B_CAS_CARD_ERROR_TRANSMIT_FAILED);
    CHECK(transmissions == before + 3);
    emm_length = 8; emm_code = 0xa101;
    CHECK(card->proc_emm(card, payload, 1) == B_CAS_CARD_ERROR_TRANSMIT_FAILED);
    emm_code = 0x2100; emm_sw = 0x6581;
    CHECK(card->proc_emm(card, payload, 1) == B_CAS_CARD_ERROR_TRANSMIT_FAILED);
    emm_sw = 0x9000;
    CHECK(card->proc_emm(card, payload, 1) == 0);
    /* Reinitialize the same object with a B-CAS reader, then grow both arrays. */
    acas_only = 0;
    CHECK(card->init(card) == 0);
    CHECK(private_data(card)->id.count == 0 && private_data(card)->pwc.count == 0);
    CHECK(card->get_pwr_on_ctrl(card, &power) == 0 && power.count == 20);
    CHECK(card->get_id(card, &ids) == 0 && ids.count == 30);
    CHECK(card->proc_ecm(card, &ecm, payload, 1) == 0);
    CHECK(card->proc_emm(card, payload, 1) == 0);
    card->release(card);
    puts("B25 card regression passed");
    return 0;
}
