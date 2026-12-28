/* Stands in for libasound.so.2 in the tests: writes down each event with the time it is due. */
#include <stdint.h>
#include <string.h>
#include <time.h>
struct Log { int64_t due; uint8_t type, channel, note, velocity; };
struct Log fake_log[100000];
int fake_count, fake_opens, fake_closes, fake_fail;
char fake_name[64];
int snd_seq_open(void** s, const char* n, int a, int b) { (void)n; (void)a; (void)b; if (fake_fail) return -2; *s = &fake_opens; ++fake_opens; return 0; }
int snd_seq_close(void* s) { (void)s; ++fake_closes; return 0; }
int snd_seq_set_client_name(void* s, const char* n) { (void)s; strncpy(fake_name, n, 63); return 0; }
int snd_seq_create_simple_port(void* s, const char* n, unsigned c, unsigned t) { (void)s; (void)n; (void)c; (void)t; return 0; }
int snd_seq_alloc_queue(void* s) { (void)s; return 3; }
int snd_seq_control_queue(void* s, int q, int t, int v, void* e) { (void)s; (void)q; (void)t; (void)v; (void)e; return 0; }
int snd_seq_drain_output(void* s) { (void)s; return 0; }
int snd_seq_event_output(void* s, const uint8_t* e)
{
    struct timespec t; uint32_t sec, ns; struct Log* l;
    (void)s;
    clock_gettime(CLOCK_MONOTONIC, &t);
    memcpy(&sec, e + 4, 4); memcpy(&ns, e + 8, 4);
    if (fake_count >= 100000) return -1;
    l = &fake_log[fake_count++];
    l->due = t.tv_sec * 1000000000LL + t.tv_nsec + (e[3] == 3 ? sec * 1000000000LL + ns : 0);
    l->type = e[0]; l->channel = e[16]; l->note = e[17]; l->velocity = e[18];
    return 28;
}
