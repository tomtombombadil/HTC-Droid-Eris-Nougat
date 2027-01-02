void msg(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
/* web.c: the page that takes music */
extern volatile int web_files;          /* changes made to the music folder */
int web_start(const char *music, const char *spare, int port);
void web_code(char *out);                /* 5 bytes: four digits for the browser */
int web_busy(int *percent, char *name, int room);       /* a file is on its way */
