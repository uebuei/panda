#ifndef SD_NET_H
#define SD_NET_H
#define NET_SLOTS 4
enum { NETK_LEFT, NETK_RIGHT, NETK_UP, NETK_DOWN, NETK_A, NETK_B, NETK_OK, NETK_BACK, NETK_COUNT };
typedef void (*NetKeyFn)(int slot, int key, int down);
typedef void (*NetSteerFn)(int slot, int on, float v);
typedef void (*NetSlotFn)(int slot, int connected);
int NetStart(const char *padHtml, int len, NetKeyFn kf, NetSteerFn sf, NetSlotFn slf);
void NetPoll(double t);
void NetStop(void);   // chiude tutto (su Android il processo può restare vivo dopo l'uscita)
const char *NetURL(void);
void NetRefreshIP(void);
void NetSetMode(char m);     // 'm' menu, 'r' gara
void NetVibrate(int slot, int ms);
int NetSlotConnected(int slot);
int NetCount(void);
#endif
