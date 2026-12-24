#include "ck.h"

#include <string.h>

uint64_t ck_mix(uint64_t x) {
    x += UINT64_C(0x9e3779b97f4a7c15);
    x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
    return x ^ (x >> 31);
}

uint32_t ck_rand(ck_rng* r) {
    r->s += UINT64_C(0x9e3779b97f4a7c15);
    return (uint32_t)(ck_mix(r->s) >> 32);
}

float ck_randf(ck_rng* r) { return (float)(ck_rand(r) >> 8) * (1.0f / 16777216.0f); }

int ck_randn(ck_rng* r, int n) {
    if (n <= 1) return 0;
    return (int)(((uint64_t)ck_rand(r) * (uint64_t)(uint32_t)n) >> 32);
}

/* Bits per allele and number of alleles, in packing order. */
static const struct { uint8_t bits, alleles; } locus_info[CK_LOCI] = {
    [CK_LOCUS_O] = {1, 2}, [CK_LOCUS_B] = {2, 3}, [CK_LOCUS_D] = {1, 2}, [CK_LOCUS_A] = {1, 2},
    [CK_LOCUS_T] = {1, 2}, [CK_LOCUS_TI] = {1, 2}, [CK_LOCUS_SP] = {1, 2}, [CK_LOCUS_I] = {1, 2},
    [CK_LOCUS_W] = {2, 3}, [CK_LOCUS_C] = {2, 3}, [CK_LOCUS_L] = {1, 2},
    [CK_LOCUS_WX] = {3, 8}, [CK_LOCUS_EYE] = {3, 8}, [CK_LOCUS_SIZE] = {3, 8},
};

#define GENOME_VERSION 1U

int ck_allele_count(ck_locus locus) {
    return (unsigned)locus < CK_LOCI ? locus_info[locus].alleles : 0;
}

const char* ck_locus_name(ck_locus locus) {
    static const char* const names[CK_LOCI] = {
        "orange", "brown", "dilute", "agouti", "tabby", "ticked", "spotted", "silver",
        "white", "points", "long hair", "white extent", "eye colour", "size"};
    return (unsigned)locus < CK_LOCI ? names[locus] : "";
}

const char* ck_allele_name(ck_locus locus, int allele) {
    static const char* const names[CK_LOCUS_WX][3] = {
        {"o", "O", ""}, {"B", "b", "b'"}, {"D", "d", ""}, {"A", "a", ""}, {"Mc", "mc", ""}, {"+", "Ti", ""},
        {"sp", "Sp", ""}, {"i", "I", ""}, {"w", "ws", "W"}, {"C", "cb", "cs"}, {"L", "l", ""}};
    static const char* const steps[8] = {"0", "1", "2", "3", "4", "5", "6", "7"};
    if ((unsigned)locus >= CK_LOCI || allele < 0 || allele >= locus_info[locus].alleles) return "";
    return locus < CK_LOCUS_WX ? names[locus][allele] : steps[allele];
}

ck_genome ck_genome_pack(const ck_genes* g) {
    uint64_t bits = GENOME_VERSION;
    int at = 4;
    for (int l = 0; l < CK_LOCI; l++) {
        for (int c = 0; c < 2; c++) {
            bits |= (uint64_t)(g->a[l][c] & ((1U << locus_info[l].bits) - 1U)) << at;
            at += locus_info[l].bits;
        }
    }
    bits |= (uint64_t)(g->karyotype & 3U) << at;
    at += 2;
    bits |= (uint64_t)(g->noise & 0xfffU) << at;
    return bits;
}

int ck_genome_unpack(ck_genome genome, ck_genes* out) {
    memset(out, 0, sizeof(*out));
    if ((genome & 15U) != GENOME_VERSION) return 0;
    int at = 4;
    for (int l = 0; l < CK_LOCI; l++) {
        for (int c = 0; c < 2; c++) {
            out->a[l][c] = (uint8_t)((genome >> at) & ((1U << locus_info[l].bits) - 1U));
            if (out->a[l][c] >= locus_info[l].alleles) return 0;
            at += locus_info[l].bits;
        }
    }
    out->karyotype = (uint8_t)((genome >> at) & 3U);
    if (out->karyotype > CK_XXY) return 0;
    /* A tom has no second X, so nothing may be stored there. */
    if (out->karyotype == CK_XY && out->a[CK_LOCUS_O][1]) return 0;
    at += 2;
    out->noise = (uint16_t)((genome >> at) & 0xfffU);
    return ck_genome_pack(out) == genome;
}

static const char base32[] = "0123456789abcdefghjkmnpqrstvwxyz";

void ck_genome_code(ck_genome genome, char out[CK_CODE_LEN + 1]) {
    for (int i = CK_CODE_LEN - 1; i >= 0; i--) {
        out[i] = base32[genome & 31U];
        genome >>= 5;
    }
    out[CK_CODE_LEN] = '\0';
}

static int digit32(char c) {
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    if (c == 'o') c = '0';
    if (c == 'i' || c == 'l') c = '1';
    for (int i = 0; i < 32; i++) if (base32[i] == c) return i;
    return -1;
}

int ck_genome_parse(const char* text, size_t len, ck_genome* out) {
    if (!text || len == 0) return 0;
    if (len == CK_CODE_LEN) {
        uint64_t v = 0;
        for (size_t i = 0; i < len; i++) {
            int d = digit32(text[i]);
            if (d < 0 || (i == 0 && d > 15)) return 0;
            v = (v << 5) | (uint64_t)(unsigned)d;
        }
        ck_genes g;
        if (!ck_genome_unpack(v, &g)) return 0;
        *out = v;
        return 1;
    }
    if (len > 10) return 0;
    uint64_t seed = 0;
    for (size_t i = 0; i < len; i++) {
        if (text[i] < '0' || text[i] > '9') return 0;
        seed = seed * 10U + (uint64_t)(text[i] - '0');
    }
    if (seed > UINT32_MAX) return 0;
    *out = ck_genome_from_seed((uint32_t)seed);
    return 1;
}

/* Allele frequencies in percent for a made-up city full of random-bred cats.
 * They are round numbers in the range street-cat surveys report, not the
 * result of one survey. */
static uint8_t street_allele(ck_rng* r, ck_locus l) {
    int p = ck_randn(r, 1000);
    switch (l) {
        case CK_LOCUS_O: return p < 250;
        case CK_LOCUS_B: return p < 15 ? 2 : p < 95 ? 1 : 0;
        case CK_LOCUS_D: return p < 360;
        case CK_LOCUS_A: return p < 640;
        case CK_LOCUS_T: return p < 460;
        case CK_LOCUS_TI: return p < 50;
        case CK_LOCUS_SP: return p < 400;
        case CK_LOCUS_I: return p < 80;
        case CK_LOCUS_W: return p < 12 ? 2 : p < 350 ? 1 : 0;
        case CK_LOCUS_C: return p < 90 ? 2 : p < 115 ? 1 : 0;
        case CK_LOCUS_L: return p < 330;
        default: return (uint8_t)ck_randn(r, 8);
    }
}

ck_genome ck_genome_from_seed(uint32_t seed) {
    ck_rng r = {ck_mix(UINT64_C(0xca7) << 32 | seed)};
    ck_genes g;
    memset(&g, 0, sizeof(g));
    for (int l = 0; l < CK_LOCI; l++)
        for (int c = 0; c < 2; c++) g.a[l][c] = street_allele(&r, (ck_locus)l);
    g.karyotype = ck_randn(&r, 2) ? CK_XX : CK_XY;
    /* Rarely a tom inherits two X chromosomes; he is the male who can be
     * tortoiseshell, and he is sterile. */
    if (g.karyotype == CK_XY && ck_randn(&r, 1000) == 0) g.karyotype = CK_XXY;
    if (g.karyotype == CK_XY) g.a[CK_LOCUS_O][1] = 0;
    g.noise = (uint16_t)ck_randn(&r, 4096);
    return ck_genome_pack(&g);
}

int ck_cross(ck_genome queen, ck_genome tom, ck_rng* rng, ck_genome* kitten) {
    ck_genes q, t, k;
    if (!ck_genome_unpack(queen, &q) || !ck_genome_unpack(tom, &t)) return 0;
    if (q.karyotype != CK_XX || t.karyotype != CK_XY) return 0;
    memset(&k, 0, sizeof(k));
    for (int l = 0; l < CK_LOCI; l++) {
        k.a[l][0] = q.a[l][ck_rand(rng) >> 31];
        k.a[l][1] = t.a[l][ck_rand(rng) >> 31];
    }
    /* The father gives his X or his Y, and orange sits on the X. */
    if (ck_rand(rng) >> 31) {
        k.karyotype = CK_XX;
        k.a[CK_LOCUS_O][1] = t.a[CK_LOCUS_O][0];
    } else {
        k.karyotype = CK_XY;
        k.a[CK_LOCUS_O][1] = 0;
    }
    k.noise = (uint16_t)(ck_rand(rng) & 0xfffU);
    *kitten = ck_genome_pack(&k);
    return 1;
}

int ck_litter(ck_genome queen, ck_genome tom, uint32_t number, ck_genome out[CK_LITTER_MAX]) {
    ck_rng r = {ck_mix(queen ^ ck_mix(tom ^ ck_mix(number)))};
    static const uint8_t sizes[16] = {2, 3, 3, 3, 4, 4, 4, 4, 4, 5, 5, 5, 5, 6, 6, 7};
    int n = sizes[ck_randn(&r, 16)];
    for (int i = 0; i < n; i++) if (!ck_cross(queen, tom, &r, &out[i])) return 0;
    return n;
}

uint32_t ck_next_seed_of(uint32_t seed, ck_karyotype sex) {
    ck_genes g;
    do {
        seed++;
        (void)ck_genome_unpack(ck_genome_from_seed(seed), &g);
    } while (g.karyotype != sex);
    return seed;
}
