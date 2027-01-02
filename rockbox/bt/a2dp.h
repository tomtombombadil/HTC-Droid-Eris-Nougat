/* the music connection of eris-bt */
enum { A2DP_OFF, A2DP_CONNECTING, A2DP_READY, A2DP_PLAYING };
extern volatile int a2dp_state;
extern char a2dp_note[100];
extern unsigned char a2dp_addr[6];
void a2dp_init(const char *pcm_pipe, int wake_fd, const char *fake);
void a2dp_connect(const unsigned char *addr);   /* in a thread of its own; ends an older connection first */
void a2dp_close(void);
int a2dp_dial(int psm, int *mtu);
/* avrcp.c: the buttons of the other side */
void avrcp_init(const char *pipe, const char *fake);
void avrcp_playing(int on);
void msg(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
