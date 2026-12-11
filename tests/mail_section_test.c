#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../aribb25/arib_std_b25.c"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static int received, decryptions;
static uint8_t result[32];
static uint32_t result_size;

static uint32_t section_crc(const uint8_t *data, size_t length)
{
    uint32_t crc = 0xffffffffU;
    for(size_t i = 0; i < length; ++i){
        crc ^= (uint32_t)data[i] << 24;
        for(int bit = 0; bit < 8; ++bit)
            crc = (crc & 0x80000000U) ? (crc << 1) ^ 0x04c11db7U : crc << 1;
    }
    return crc;
}

static void on_mail(void *opaque, const ARIB_STD_B25_MAIL_MESSAGE *message)
{
    (void)opaque;
    CHECK(message->error == 0);
    ++received;
    result_size = message->size;
    memcpy(result, message->data, message->size);
}

static int decode(void *card, const uint8_t *id, uint8_t protocol, uint8_t broadcaster,
                  uint8_t control, const uint8_t *src, int len, uint8_t *dst, int *dst_len)
{
    (void)card; (void)id; (void)protocol; (void)broadcaster; (void)control;
    CHECK(*dst_len >= len);
    memcpy(dst, src, len);
    *dst_len = len;
    ++decryptions;
    return 0;
}

int main(void)
{
    ARIB_STD_B25_PRIVATE_DATA state = {0};
    B_CAS_CARD card = {0};
    int64_t id = 0x010203040506LL;
    state.ca_system_id = 5;
    state.casid.data = &id;
    state.casid.count = 1;
    state.bcas = &card;
    card.proc_emm_message = decode;
    state.mail_callback = on_mail;
    uint8_t individual[] = {1,2,3,4,5,6,0,7,0xff,2,3,2,1,2,3,0,0,0,0};
    TS_SECTION section = {0};
    section.data = individual;
    section.tail = individual + sizeof(individual);
    CHECK(proc_emm_message(&state, &section) == 0);
    CHECK(received == 1 && decryptions == 0 && result_size == 3 && result[0] == 1);
    individual[8] = 1;
    CHECK(proc_emm_message(&state, &section) == 0);
    CHECK(received == 2 && decryptions == 1 && result_size == 3 && result[2] == 3);
    individual[0] = 9;
    CHECK(proc_emm_message(&state, &section) == 0 && received == 2);
    uint8_t common[] = {2,0,0,0,0,0,1,0,2,0x1a,0,0,0,0,0};
    section.hdr.table_id_extension = 12;
    section.data = common;
    section.tail = common + sizeof(common);
    CHECK(proc_emm_message(&state, &section) == 0);
    CHECK(received == 3 && result_size == 2 && result[0] == 0x1a);

    /* Feed an actual section through the existing TS section assembler and EMM dispatcher. */
    uint8_t packet[188];
    memset(packet, 0xff, sizeof(packet));
    packet[0] = 0;
    uint8_t *raw = packet + 1;
    const uint8_t header[] = {0x85,0xb0,24,0,0,0xc1,0,0};
    memcpy(raw, header, sizeof(header));
    individual[0] = 1;
    individual[8] = 0xff;
    memcpy(raw + sizeof(header), individual, 15);
    uint32_t crc = section_crc(raw, 23);
    raw[23] = (uint8_t)(crc >> 24);
    raw[24] = (uint8_t)(crc >> 16);
    raw[25] = (uint8_t)(crc >> 8);
    raw[26] = (uint8_t)crc;
    TS_HEADER ts = {0};
    ts.pid = 0x123;
    ts.payload_unit_start_indicator = 1;
    state.emm = create_ts_section_parser();
    CHECK(state.emm != NULL);
    CHECK(state.emm->put(state.emm, &ts, packet, sizeof(packet)) == 0);
    CHECK(state.emm->get_count(state.emm) == 1);
    CHECK(proc_emm(&state) == 0);
    CHECK(received == 4 && result_size == 3 && result[0] == 1);
    state.emm->release(state.emm);
    return 0;
}
