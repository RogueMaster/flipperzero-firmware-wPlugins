#include "check.h"
#include "snapshot.h"
#include <mbedtls/sha256.h>
#include <string.h>

// Only the bounded DER subset needed to locate a document signer. No trust
// decision is made about CMS signatures, X.509 chains or individual DGs.
typedef struct {
    const uint8_t* p;
    size_t n;
} Span;

typedef struct {
    Span der, issuer, serial, ski;
    bool is_ca;
} Cert;

const char* snapshot_date(void) {
    return LIST_DATE;
}

static bool equal(Span a, Span b) {
    return a.n && a.n == b.n && !memcmp(a.p, b.p, a.n);
}

static bool next(Span s, uint8_t tag) {
    return s.n && *s.p == tag;
}

static size_t tlv_size(Span s, uint8_t tag, size_t* header) {
    if(s.n < 2 || *s.p != tag) return 0;
    size_t length = s.p[1];
    *header = 2;
    if(length >= 128) {
        size_t n = length - 128;
        if(!n || n > 2 || s.n < 2 + n || !s.p[2]) return 0;
        length = s.p[2];
        if(n == 2) length = (length << 8) | s.p[3];
        if(length < 128) return 0;
        *header += n;
    }
    return *header + length;
}

size_t sod_length(const uint8_t* data, size_t available) {
    size_t header;
    size_t size = tlv_size((Span){data, available}, 0x77, &header);
    return size && size > header ? size : 0;
}

static bool take(Span* s, uint8_t tag, Span* body) {
    size_t header;
    size_t size = tlv_size(*s, tag, &header);
    if(!size || size > s->n) return false;
    if(body) *body = (Span){s->p + header, size - header};
    s->p += size;
    s->n -= size;
    return true;
}

static bool single(Span s, uint8_t tag, Span* body) {
    return take(&s, tag, body) && !s.n;
}

static bool oid(Span* s, const uint8_t* id, size_t len) {
    Span val;
    return take(s, 6, &val) && equal(val, (Span){id, len});
}

static bool serial(Span* s, Span* result) {
    if(!take(s, 2, result) || !result->n || (result->p[0] & 0x80)) return false;
    if(!result->p[0]) {
        if(result->n < 2 || !(result->p[1] & 0x80)) return false;
        result->p++;
        result->n--;
    }
    return result->n <= 20;
}

// CRL uses PrintableString where some DSCs use UTF8String. Require the same
// attribute OIDs and values, in order, with single-valued RDNs.
static bool attribute(Span* s, Span* type, Span* val) {
    Span rdn, pair;
    if(!take(s, 0x31, &rdn) || !single(rdn, 0x30, &pair) || !take(&pair, 6, type)) return false;
    return single(pair, 0x13, val) || single(pair, 0x0c, val);
}

static bool same_name(Span a, Span b) {
    if(equal(a, b)) return true;
    while(a.n && b.n) {
        Span at, av, bt, bv;
        if(!attribute(&a, &at, &av) || !attribute(&b, &bt, &bv) || !equal(at, bt) ||
           !equal(av, bv))
            return false;
    }
    return !a.n && !b.n;
}

static bool extensions(Span ext, Cert* cert) {
    static const uint8_t ski_oid[] = {0x55, 0x1d, 0x0e};
    static const uint8_t constraints_oid[] = {0x55, 0x1d, 0x13};
    Span all;
    if(!single(ext, 0x30, &all)) return false;
    while(all.n) {
        Span item, name, value;
        if(!take(&all, 0x30, &item) || !take(&item, 6, &name)) return false;
        if(next(item, 1) && !take(&item, 1, NULL)) return false;
        if(!single(item, 4, &value)) return false;
        if(equal(name, (Span){ski_oid, sizeof(ski_oid)})) {
            if(cert->ski.n || !single(value, 4, &cert->ski) || !cert->ski.n) return false;
        } else if(equal(name, (Span){constraints_oid, sizeof(constraints_oid)})) {
            Span constraints, ca;
            if(!single(value, 0x30, &constraints)) return false;
            if(next(constraints, 1)) {
                if(!take(&constraints, 1, &ca) || ca.n != 1) return false;
                if(*ca.p) cert->is_ca = true;
            }
        }
    }
    return true;
}

static bool certificate(Span* chain, Cert* cert) {
    Span top, tbs, alg, sig, version, validity, subject, key, ext;
    const uint8_t* start = chain->p;
    if(!take(chain, 0x30, &top) || !take(&top, 0x30, &tbs) || !take(&top, 0x30, &alg) || !alg.n ||
       !single(top, 3, &sig) || sig.n < 2 || sig.p[0] != 0)
        return false;
    *cert = (Cert){.der = {start, (size_t)(chain->p - start)}};
    if(next(tbs, 0xa0) && (!take(&tbs, 0xa0, &version) || !single(version, 2, NULL))) return false;
    if(!serial(&tbs, &cert->serial) || !take(&tbs, 0x30, &alg) || !alg.n ||
       !take(&tbs, 0x30, &cert->issuer) || !cert->issuer.n || !take(&tbs, 0x30, &validity) ||
       !validity.n || !take(&tbs, 0x30, &subject) || !take(&tbs, 0x30, &key) || !key.n)
        return false;
    if(next(tbs, 0x81) && !take(&tbs, 0x81, NULL)) return false;
    if(next(tbs, 0x82) && !take(&tbs, 0x82, NULL)) return false;
    return !tbs.n || (single(tbs, 0xa3, &ext) && extensions(ext, cert));
}

// Some Chinese EF.SODs label their eContent as generic CMS id-data. Require
// a real LDS Security Object shape there, not arbitrary signed content.
static bool lds_payload(Span bytes) {
    Span body, version, alg, hash_oid, groups;
    if(!single(bytes, 0x30, &body) || !take(&body, 2, &version) || version.n != 1 ||
       version.p[0] > 1 || !take(&body, 0x30, &alg) || !take(&alg, 6, &hash_oid) || !hash_oid.n ||
       !take(&body, 0x30, &groups))
        return false;
    if(alg.n) {
        Span null_param;
        if(!single(alg, 5, &null_param) || null_param.n) return false;
    }
    if(body.n) {
        Span info;
        if(!version.p[0] || !single(body, 0x30, &info) || !take(&info, 0x13, NULL) ||
           !single(info, 0x13, NULL))
            return false;
    }
    unsigned seen = 0, count = 0;
    size_t length = 0;
    while(groups.n) {
        Span entry, number, hash;
        if(!take(&groups, 0x30, &entry) || !take(&entry, 2, &number) || number.n != 1 ||
           !number.p[0] || number.p[0] > 16 || !single(entry, 4, &hash) || hash.n < 20 ||
           hash.n > 64 || (length && length != hash.n))
            return false;
        unsigned bit = 1u << number.p[0];
        if(seen & bit) return false;
        seen |= bit;
        length = hash.n;
        count++;
    }
    return count >= 2;
}

static bool signer(Span cms, Cert* chosen, const char** issue) {
    static const uint8_t signed_data[] = {0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 1, 7, 2};
    static const uint8_t id_data[] = {0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 1, 7, 1};
    static const uint8_t lds[] = {0x67, 0x81, 8, 1, 1, 1};
    Span wrapper, data, digest, encap, kind, content, bytes, chain, infos, info, signature;
    *issue = "SOD / CMS";
    if(!oid(&cms, signed_data, sizeof(signed_data)) || !single(cms, 0xa0, &wrapper) ||
       !single(wrapper, 0x30, &data) || !take(&data, 2, NULL) || !take(&data, 0x31, &digest) ||
       !digest.n || !take(&data, 0x30, &encap))
        return false;
    *issue = "SOD / content type";
    if(!take(&encap, 6, &kind) || !single(encap, 0xa0, &content) || !single(content, 4, &bytes) ||
       !bytes.n)
        return false;
    if(!equal(kind, (Span){lds, sizeof(lds)})) {
        if(!equal(kind, (Span){id_data, sizeof(id_data)})) return false;
        *issue = "SOD / LDS layout";
        if(!lds_payload(bytes)) return false;
    }
    *issue = "SOD / missing DSC";
    if(!take(&data, 0xa0, &chain) || !chain.n) return false;
    *issue = "SOD / signer info";
    if(next(data, 0xa1) && !take(&data, 0xa1, NULL)) return false;
    if(!single(data, 0x31, &infos) || !single(infos, 0x30, &info) || !take(&info, 2, NULL))
        return false;
    Span ski = {0}, issuer = {0}, sn = {0}, id;
    if(next(info, 0x80)) {
        if(!take(&info, 0x80, &ski) || !ski.n) return false;
    } else if(
        !take(&info, 0x30, &id) || !take(&id, 0x30, &issuer) || !issuer.n || !serial(&id, &sn) ||
        id.n)
        return false;
    if(!take(&info, 0x30, NULL)) return false;
    if(next(info, 0xa0) && !take(&info, 0xa0, NULL)) return false;
    if(!take(&info, 0x30, NULL) || !take(&info, 4, &signature) || !signature.n ||
       (info.n && !single(info, 0xa1, NULL)))
        return false;

    bool found = false;
    while(chain.n) {
        Cert cert;
        *issue = "SOD / X.509";
        if(!certificate(&chain, &cert)) return false;
        if(ski.n ? equal(ski, cert.ski) :
                   (equal(sn, cert.serial) && same_name(issuer, cert.issuer))) {
            if(found) {
                *issue = "SOD / multiple DSCs";
                return false;
            }
            *chosen = cert;
            found = true;
        }
    }
    *issue = "SOD / signer ID";
    return found;
}

static CheckStatus match(const Cert* cert, const uint8_t fingerprint[32]) {
    static const uint8_t zeros[32] = {0};
    Span issuer;
    if(!single((Span){issuer_der, sizeof(issuer_der)}, 0x30, &issuer)) return CheckInvalid;
    bool scope = same_name(issuer, cert->issuer);
    for(size_t i = 0; i < sizeof(entries) / sizeof(*entries); i++) {
        const uint8_t* digest = entries[i].sha256;
        if(!equal(cert->serial, (Span){entries[i].serial, 8})) continue;
        if(!memcmp(digest, zeros, 32)) return scope ? CheckOtherRevoked : CheckOtherIssuer;
        if(!memcmp(fingerprint, digest, 32)) return CheckIncident;
        return scope ? CheckConflict : CheckOtherIssuer;
    }
    return scope ? CheckNotListed : CheckOtherIssuer;
}

void check_document(const uint8_t* data, size_t size, bool allow_bare, CheckResult* out) {
    *out = (CheckResult){.issue = "SOD / header"};
    if(!data || !size || size > MAX_FILE) return;
    Span root = {data, size}, content, body;
    bool wrapped = next(root, 0x77);
    if(wrapped) {
        if(!single(root, 0x77, &content)) return;
    } else if(allow_bare)
        content = root;
    else
        return;
    if(!single(content, 0x30, &body)) return;
    Cert cert;
    if(next(body, 6)) {
        if(!signer(body, &cert, &out->issue)) return;
    } else if(wrapped || !certificate(&content, &cert) || content.n)
        return;

    out->issue = "DSC / certificate";
    if(cert.is_ca || mbedtls_sha256(cert.der.p, cert.der.n, out->fingerprint, 0)) return;
    static const char alphabet[] = "0123456789ABCDEF";
    for(size_t i = 0; i < cert.serial.n; i++) {
        out->serial[2 * i] = alphabet[cert.serial.p[i] >> 4];
        out->serial[2 * i + 1] = alphabet[cert.serial.p[i] & 15];
    }
    out->status = match(&cert, out->fingerprint);
    out->issue = NULL;
}
