// Server locale per il pad dal telefono: HTTP (pagina del pad) + WebSocket, tutto non bloccante.
// Nessuna libreria esterna: socket POSIX / Winsock, SHA-1 e base64 scritti qui.
#include "net.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #include <winsock2.h>
  #include <ws2tcpip.h>
  typedef SOCKET sock_t;
  #define BADSOCK INVALID_SOCKET
  #define closesock closesocket
  static int nb(sock_t s) { u_long m = 1; return ioctlsocket(s, FIONBIO, &m); }
  #define WOULDBLOCK() (WSAGetLastError() == WSAEWOULDBLOCK)
#else
  #include <sys/types.h>
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <netinet/tcp.h>
  #include <arpa/inet.h>
  #include <unistd.h>
  #include <fcntl.h>
  #include <errno.h>
  #if !defined(__ANDROID__) || __ANDROID_API__ >= 24
  #include <ifaddrs.h>
  #endif
  #include <signal.h>
  #include <sys/ioctl.h>
  #include <net/if.h>
  typedef int sock_t;
  #define BADSOCK (-1)
  #define closesock close
  static int nb(sock_t s) { return fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK); }
  #define WOULDBLOCK() (errno == EAGAIN || errno == EWOULDBLOCK)
#endif

#define MAXC 12
typedef struct { sock_t s; int ws; int slot; char id[24]; unsigned char in[8192]; int inl; double last, closing; } Client;
static sock_t lsock = BADSOCK;
static Client cl[MAXC];
static int port = 0;
static char ipstr[64] = "";
static const char *padHtml = 0; static int padLen = 0;
static char slotOwner[NET_SLOTS][24];   // id del telefono che possiede lo slot (ricollegandosi lo ritrova)
static int slotActive[NET_SLOTS];
static char mode = 'm';
static NetKeyFn keyCb = 0; static NetSteerFn steerCb = 0; static NetSlotFn slotCb = 0;
static double nowT = 0;

// ---------- SHA-1 + base64 (per l'handshake WebSocket) ----------
typedef struct { uint32_t h[5]; uint64_t n; unsigned char b[64]; int bl; } Sha1;
#define ROL(v, b) (((v) << (b)) | ((v) >> (32 - (b))))
static void sha1blk(Sha1 *c, const unsigned char *p) {
    uint32_t w[80], a = c->h[0], b = c->h[1], d = c->h[3], e = c->h[4], cc = c->h[2];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] << 24 | p[i * 4 + 1] << 16 | p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 80; i++) w[i] = ROL(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    for (int i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20) { f = (b & cc) | (~b & d); k = 0x5A827999; } else if (i < 40) { f = b ^ cc ^ d; k = 0x6ED9EBA1; }
        else if (i < 60) { f = (b & cc) | (b & d) | (cc & d); k = 0x8F1BBCDC; } else { f = b ^ cc ^ d; k = 0xCA62C1D6; }
        uint32_t t = ROL(a, 5) + f + e + k + w[i]; e = d; d = cc; cc = ROL(b, 30); b = a; a = t;
    }
    c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d; c->h[4] += e;
}
static void sha1(const unsigned char *data, size_t len, unsigned char out[20]) {
    Sha1 c = { { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 }, 0, {0}, 0 };
    for (size_t i = 0; i < len; i++) { c.b[c.bl++] = data[i]; if (c.bl == 64) { sha1blk(&c, c.b); c.bl = 0; } }
    uint64_t bits = (uint64_t)len * 8; c.b[c.bl++] = 0x80;
    if (c.bl > 56) { while (c.bl < 64) c.b[c.bl++] = 0; sha1blk(&c, c.b); c.bl = 0; }
    while (c.bl < 56) c.b[c.bl++] = 0;
    for (int i = 7; i >= 0; i--) c.b[c.bl++] = (unsigned char)(bits >> (i * 8));
    sha1blk(&c, c.b);
    for (int i = 0; i < 20; i++) out[i] = (unsigned char)(c.h[i / 4] >> (24 - (i % 4) * 8));
}
static void b64(const unsigned char *in, int n, char *out) {
    static const char *t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int o = 0;
    for (int i = 0; i < n; i += 3) {
        uint32_t v = in[i] << 16 | (i + 1 < n ? in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
        out[o++] = t[v >> 18 & 63]; out[o++] = t[v >> 12 & 63];
        out[o++] = i + 1 < n ? t[v >> 6 & 63] : '='; out[o++] = i + 2 < n ? t[v & 63] : '=';
    }
    out[o] = 0;
}

// ---------- invio ----------
static void sendRaw(Client *c, const void *d, int n) {
    const char *p = d;
    double t0 = nowT;
    while (n > 0) {
        int k = (int)send(c->s, p, n, 0
#ifdef MSG_NOSIGNAL
            | MSG_NOSIGNAL
#endif
        );
        if (k > 0) { p += k; n -= k; continue; }
        if (k < 0 && WOULDBLOCK()) { if (++t0 > nowT + 20000) break; continue; }   // pagina piccola: aspettiamo un attimo
        break;
    }
}
static void wsSend(Client *c, const char *msg) {
    unsigned char h[4]; int n = (int)strlen(msg), hl = 2;
    h[0] = 0x81;
    if (n < 126) h[1] = (unsigned char)n; else { h[1] = 126; h[2] = (unsigned char)(n >> 8); h[3] = (unsigned char)n; hl = 4; }
    sendRaw(c, h, hl); sendRaw(c, msg, n);
}
static void dropClient(Client *c) {
    if (c->s == BADSOCK) return;
    closesock(c->s); c->s = BADSOCK;
    if (c->ws && c->slot >= 0) {
        int still = 0;
        for (int i = 0; i < MAXC; i++) if (cl[i].s != BADSOCK && cl[i].ws && cl[i].slot == c->slot) still = 1;
        if (!still) { slotActive[c->slot] = 0; if (keyCb) for (int k = 0; k < NETK_COUNT; k++) keyCb(c->slot, k, 0); if (steerCb) steerCb(c->slot, 0, 0); if (slotCb) slotCb(c->slot, 0); }
    }
    c->ws = 0; c->slot = -1; c->inl = 0;
}

// ---------- IP locale ----------
static void findIP(void) {
    strcpy(ipstr, "");
    sock_t u = socket(AF_INET, SOCK_DGRAM, 0);
    if (u != BADSOCK) {
        struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(53);
        a.sin_addr.s_addr = inet_addr("8.8.8.8");
        if (connect(u, (struct sockaddr *)&a, sizeof a) == 0) {
            struct sockaddr_in me; socklen_t l = sizeof me;
            if (getsockname(u, (struct sockaddr *)&me, &l) == 0 && me.sin_addr.s_addr != 0) inet_ntop(AF_INET, &me.sin_addr, ipstr, sizeof ipstr);
        }
        closesock(u);
    }
#if !defined(_WIN32) && (!defined(__ANDROID__) || __ANDROID_API__ >= 24)   // getifaddrs: su Android solo da 7.0
    if (!ipstr[0] || !strncmp(ipstr, "127.", 4)) {
        struct ifaddrs *ia, *p;
        if (getifaddrs(&ia) == 0) {
            for (p = ia; p; p = p->ifa_next) if (p->ifa_addr && p->ifa_addr->sa_family == AF_INET) {
                char b[64]; inet_ntop(AF_INET, &((struct sockaddr_in *)p->ifa_addr)->sin_addr, b, sizeof b);
                if (strncmp(b, "127.", 4)) { strcpy(ipstr, b); break; }
            }
            freeifaddrs(ia);
        }
    }
#endif
#if !defined(_WIN32)
    if (!ipstr[0] || !strncmp(ipstr, "127.", 4)) {   // rete di casa senza internet: elenco delle interfacce (va anche su Android 5)
        sock_t q = socket(AF_INET, SOCK_DGRAM, 0);
        if (q != BADSOCK) {
            struct ifreq fr[16]; struct ifconf ic; ic.ifc_len = sizeof fr; ic.ifc_req = fr;
            if (ioctl(q, SIOCGIFCONF, &ic) == 0)
                for (int i = 0; i < (int)(ic.ifc_len / sizeof fr[0]); i++) {
                    struct sockaddr_in *sa = (struct sockaddr_in *)&fr[i].ifr_addr; char b[64];
                    if (sa->sin_family != AF_INET) continue;
                    inet_ntop(AF_INET, &sa->sin_addr, b, sizeof b);
                    if (strncmp(b, "127.", 4)) { strcpy(ipstr, b); break; }
                }
            closesock(q);
        }
    }
#endif
    if (!ipstr[0]) strcpy(ipstr, "127.0.0.1");
}

int NetStart(const char *html, int len, NetKeyFn kf, NetSteerFn sf, NetSlotFn slf) {
    padHtml = html; padLen = len; keyCb = kf; steerCb = sf; slotCb = slf;
#ifdef _WIN32
    WSADATA wd; WSAStartup(MAKEWORD(2, 2), &wd);
#else
    signal(SIGPIPE, SIG_IGN);
#endif
    for (int i = 0; i < MAXC; i++) { cl[i].s = BADSOCK; cl[i].slot = -1; }
    for (int p = 8080; p < 8100; p++) {
        sock_t s = socket(AF_INET, SOCK_STREAM, 0); if (s == BADSOCK) return 0;
        int one = 1;
#ifdef _WIN32
        // su Windows SO_REUSEADDR permette di "rubare" una porta già usata da un altro programma: i telefoni finirebbero
        // da lui. Con SO_EXCLUSIVEADDRUSE la porta occupata viene saltata e si passa alla successiva.
        setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&one, sizeof one);
#else
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
#endif
        struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((unsigned short)p); a.sin_addr.s_addr = INADDR_ANY;
        if (bind(s, (struct sockaddr *)&a, sizeof a) == 0 && listen(s, 8) == 0) { nb(s); lsock = s; port = p; break; }
        closesock(s);
    }
    findIP();
    return lsock != BADSOCK;
}
void NetStop(void) {
    for (int i = 0; i < MAXC; i++) if (cl[i].s != BADSOCK) { closesock(cl[i].s); cl[i].s = BADSOCK; cl[i].ws = 0; cl[i].slot = -1; cl[i].closing = 0; }
    if (lsock != BADSOCK) { closesock(lsock); lsock = BADSOCK; }
    memset(slotActive, 0, sizeof slotActive);
}
const char *NetURL(void) { static char u[96]; if (lsock == BADSOCK) return ""; snprintf(u, sizeof u, "http://%s:%d", ipstr, port); return u; }
void NetRefreshIP(void) { findIP(); }
int NetSlotConnected(int s) { return s >= 0 && s < NET_SLOTS && slotActive[s]; }
int NetCount(void) { int n = 0; for (int i = 0; i < NET_SLOTS; i++) n += slotActive[i]; return n; }

void NetSetMode(char m) {
    if (m == mode) return; mode = m;
    char b[4] = { 'M', m, 0 };
    for (int i = 0; i < MAXC; i++) if (cl[i].s != BADSOCK && cl[i].ws) wsSend(&cl[i], b);
}
void NetVibrate(int slot, int ms) {
    char b[16]; snprintf(b, sizeof b, "V%d", ms);
    for (int i = 0; i < MAXC; i++) if (cl[i].s != BADSOCK && cl[i].ws && cl[i].slot == slot) wsSend(&cl[i], b);
}

static int keyIdx(char c) {
    switch (c) { case 'L': return NETK_LEFT; case 'R': return NETK_RIGHT; case 'U': return NETK_UP; case 'D': return NETK_DOWN;
    case 'A': return NETK_A; case 'B': return NETK_B; case 'O': return NETK_OK; case 'X': return NETK_BACK; }
    return -1;
}
static void onMsg(Client *c, const char *m, int n) {
    c->last = nowT;
    if (m[0] == 'h') {   // saluto: id persistente del telefono
        int l = n - 1 < 23 ? n - 1 : 23; memcpy(c->id, m + 1, l); c->id[l] = 0;
        int s = -1;
        for (int i = 0; i < NET_SLOTS; i++) if (slotOwner[i][0] && !strcmp(slotOwner[i], c->id)) { s = i; break; }
        if (s < 0) for (int i = 0; i < NET_SLOTS; i++) if (!slotActive[i]) { s = i; break; }
        if (s < 0) { wsSend(c, "F"); return; }
        // un altro collegamento dello stesso telefono? chiudiamo quello vecchio
        for (int i = 0; i < MAXC; i++) if (&cl[i] != c && cl[i].s != BADSOCK && cl[i].ws && cl[i].slot == s) { closesock(cl[i].s); cl[i].s = BADSOCK; cl[i].ws = 0; cl[i].slot = -1; }
        c->slot = s; strcpy(slotOwner[s], c->id); slotActive[s] = 1;
        char b[8]; snprintf(b, sizeof b, "S%d", s); wsSend(c, b);
        char mm[4] = { 'M', mode, 0 }; wsSend(c, mm);
        if (slotCb) slotCb(s, 1);
        return;
    }
    if (c->slot < 0) return;
    if (m[0] == 'k' && n >= 3) { int k = keyIdx(m[1]); if (k >= 0 && keyCb) keyCb(c->slot, k, m[2] == '1'); }
    else if (m[0] == 's') { if (steerCb) { if (n > 1) { char b[16]; int l = n - 1 < 15 ? n - 1 : 15; memcpy(b, m + 1, l); b[l] = 0; steerCb(c->slot, 1, (float)atof(b)); } else steerCb(c->slot, 0, 0); } }
}

static void handleHttp(Client *c) {
    c->in[c->inl] = 0;
    char *req = (char *)c->in;
    if (!strstr(req, "\r\n\r\n")) { if (c->inl > 6000) dropClient(c); return; }
    char *key = strstr(req, "Sec-WebSocket-Key:"); if (!key) key = strstr(req, "sec-websocket-key:");
    if (!strncmp(req, "GET /ws", 7) && key) {
        key += 18; while (*key == ' ') key++;
        char k[128]; int i = 0; while (key[i] && key[i] != '\r' && i < 100) { k[i] = key[i]; i++; } k[i] = 0;
        strcat(k, "258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
        unsigned char h[20]; char acc[40]; sha1((unsigned char *)k, strlen(k), h); b64(h, 20, acc);
        char resp[256]; int n = snprintf(resp, sizeof resp, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n", acc);
        sendRaw(c, resp, n);
        c->ws = 1; c->inl = 0; c->last = nowT;
        return;
    }
    if (!strncmp(req, "GET / ", 6) || !strncmp(req, "GET /pad", 8) || !strncmp(req, "GET /?", 6)) {
        char hd[256]; int n = snprintf(hd, sizeof hd, "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %d\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n", padLen);
        sendRaw(c, hd, n); sendRaw(c, padHtml, padLen);
    } else {
        const char *nf = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        sendRaw(c, nf, (int)strlen(nf));
    }
    // Chiusura "gentile": prima si chiude solo l'invio e si aspetta che il telefono abbia letto tutto.
    // Chiudendo subito, con dati ancora in arrivo, il sistema manda un reset e il browser
    // può restare con la pagina bianca (succedeva soprattutto su Windows).
#ifdef _WIN32
    shutdown(c->s, SD_SEND);
#else
    shutdown(c->s, SHUT_WR);
#endif
    c->closing = nowT; c->inl = 0;
}
static void handleWs(Client *c) {
    for (;;) {
        if (c->inl < 2) return;
        unsigned char *p = c->in; int op = p[0] & 15, masked = p[1] & 128; uint64_t len = p[1] & 127; int hl = 2;
        if (len == 126) { if (c->inl < 4) return; len = p[2] << 8 | p[3]; hl = 4; }
        else if (len == 127) { dropClient(c); return; }
        if (masked) hl += 4;
        if ((uint64_t)c->inl < hl + len) { if (hl + len > sizeof c->in) dropClient(c); return; }
        unsigned char *d = p + hl;
        if (masked) for (uint64_t i = 0; i < len; i++) d[i] ^= p[hl - 4 + (i & 3)];
        if (op == 8) { dropClient(c); return; }
        if (op == 9) { unsigned char pong[2] = { 0x8A, 0 }; sendRaw(c, pong, 2); }
        if (op == 1 && len > 0 && len < 200) { char m[201]; memcpy(m, d, (size_t)len); m[len] = 0; onMsg(c, m, (int)len); }
        int used = (int)(hl + len); memmove(c->in, c->in + used, c->inl - used); c->inl -= used;
        if (c->s == BADSOCK) return;
    }
}

void NetPoll(double t) {
    nowT = t;
    if (lsock == BADSOCK) return;
    for (;;) {
        struct sockaddr_in a; socklen_t l = sizeof a;
        sock_t s = accept(lsock, (struct sockaddr *)&a, &l);
        if (s == BADSOCK) break;
        nb(s); int one = 1; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one);
        int k = -1; for (int i = 0; i < MAXC; i++) if (cl[i].s == BADSOCK) { k = i; break; }
        if (k < 0) { closesock(s); continue; }
        memset(&cl[k], 0, sizeof cl[k]); cl[k].s = s; cl[k].slot = -1; cl[k].last = t;
    }
    for (int i = 0; i < MAXC; i++) {
        Client *c = &cl[i]; if (c->s == BADSOCK) continue;
        if (c->closing > 0) {   // pagina inviata: si scarta quel che arriva finché il telefono chiude (al massimo 3 s)
            char tmp[512]; int n;
            while ((n = (int)recv(c->s, tmp, sizeof tmp, 0)) > 0) {}
            if (n == 0 || (n < 0 && !WOULDBLOCK()) || t - c->closing > 3) { closesock(c->s); c->s = BADSOCK; c->closing = 0; }
            continue;
        }
        for (;;) {
            int room = (int)sizeof c->in - 1 - c->inl; if (room <= 0) { dropClient(c); break; }
            int n = (int)recv(c->s, (char *)c->in + c->inl, room, 0);
            if (n > 0) { c->inl += n; continue; }
            if (n == 0 || !WOULDBLOCK()) dropClient(c);
            break;
        }
        if (c->s == BADSOCK) continue;
        if (c->ws) handleWs(c); else handleHttp(c);
        if (c->s != BADSOCK && t - c->last > (c->ws ? 12.0 : 8.0)) dropClient(c);   // telefono sparito
    }
}
