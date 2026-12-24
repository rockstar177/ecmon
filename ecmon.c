#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>
#include <fcntl.h>
void print_bin(uint8_t binary);
int quick_poll(int fd, unsigned char addr);
typedef struct {
    uint8_t     addr;    /* least significant byte of the field */
    uint8_t     len;     /* 1 or 2 byte(s) */
    const char *name;    /* «CPU temp» */
    const char *unit;    /* «°C», «mV» or "" */
    bool is_signed;
    bool is_flags;
} ec_field_t;

static const ec_field_t fields[] = {
    { 0x06, 1, "Fan",                "",  0, 0},
    { 0xB0, 1, "CPU temp",           "°C",0, 0},
    { 0xB3, 1, "Skin temp",          "°C",0, 0},
    { 0xC2, 2, "Batt remain",      "mA·h",0, 0},
    { 0xC6, 2, "Batt voltage",       "mV",0, 0},
    { 0xCC, 2, "Batt full",        "mA·h",0, 0},
    { 0xD0, 2, "Batt current",       "mA",1, 0},
    { 0xbb, 1, "Radio",               "", 0, 1},
    { 0xae, 1, "Perf limit",          "", 0, 1},
    { 0xaf, 1, "Thermal flags",       "", 0 ,1},
    { 0x0c, 1, "Camera",              "", 0 ,1},
    { 0x01, 1, "VPC Data",            "", 0 ,0},
    { 0xa3, 1, "AC adapter (bit7) + OS type","", 0 ,1},
    { 0xa5, 1, "Power event",         "", 0 ,1},
    { 0xb8, 1, "Lid closed (bit 1)",  "", 0 ,1},
    { 0xc1, 1, "Batt state (02 charge / 01 discharge/ 00 - not data)", "", 0 ,0},
    { 0xce, 1, "Batt %",              "%", 0 ,0},
    { 0xd2, 2, "Batt avg current",   "mA", 1 ,0},
    { 0xde, 1, "Batt status",         "", 0 ,1},
    { 0xdf, 1, "Batt alarms (bit 1 = low capacity)","" ,0,1},
    { 0xf0, 1, "Charge flag?",        "", 0 ,1},
    { 0xd5, 1, "Voltage battery 0.1V","", 0 ,0},
    { 0xbf, 1, "Adapter plug-in",     "", 0 ,1},
    { 0xc0, 1, "Batt flags (b0 detected, b2 low, b4–6 vendor)","", 0 ,1},
    { 0xd4, 1, "Batt power",         "W", 0 ,0},
    { 0xd7, 1, "Battery temp",      "°C", 0 ,0},
    { 0xb9, 1, "Brightness level",    "", 0 ,0},
    { 0x0b, 1, "dGPU power state",    "", 0 ,1},
    { 0xe3, 2, "Cell 1",            "mV", 0 ,0},
    { 0xe5, 2, "Cell 2",            "mV", 0 ,0},
    { 0xe7, 2, "Cell 3",            "mV", 0 ,0},
    { 0xe9, 2, "Cell 4",            "mV", 0 ,0},
    { 0xbe, 1, "Battery is connected?", "", 0 ,1},
    { 0xb4, 1, "0xB4 (tracks 0x0B window)","",0 ,0},
    { 0xa4, 1, "Unknown 0xA4 (bit 5 <-> 0x0C.5)", "", 0 ,1},
    // 0xD4: battery discharge power, W (V*I), 0 on AC.
    };
#define N_FIELDS (sizeof fields / sizeof fields[0])
const ec_field_t *field_find(unsigned char addr)
{
    for (size_t i = 0; i < N_FIELDS; i++)
    {
        if(addr >= fields[i].addr && addr < (fields[i].addr + fields[i].len))
            return &fields[i];
    }
    return NULL;
}
unsigned int field_value(const uint8_t *buf, const ec_field_t *f)
{
    if(f->len == 1)
        return buf[f->addr];
    if(f->len == 2)
        return buf[f->addr] | (buf[f->addr+1] << 8);
    return buf[f->addr];
}
int main(int argc, char** argv)
{
    FILE * f = fopen("/sys/kernel/debug/ec/ec0/io","r");
    if(!f)
    {
        printf("Try first <sudo modprobe ec_sys>, and after execute this program.\n");
        return 1;
    }
    struct timespec t0, now;

    if(argc > 1 && strcmp(argv[1], "-q")==0 && argc == 2)
    {
        int prev = -1;
        clock_gettime(CLOCK_BOOTTIME, &t0);
        while (1)
        {
            usleep(20000);
            clock_gettime(CLOCK_BOOTTIME, &now);
            double t = (now.tv_sec - t0.tv_sec) + (now.tv_nsec - t0.tv_nsec) / 1e9;
            int v = quick_poll(fileno(f),0xa3);
            if(v == -1)
            {
                fclose(f);
                return 1;
            }
            int ps = (v >> 7) & 1;
            if(ps != prev)
            {
                printf("%6.1f: ",t);
                printf(ps ? "connected\n": "disconnected\n");
                fflush(stdout);
                prev = ps;
            }
        }
    }
    if(argc > 2 && strcmp(argv[1], "-q")==0)
    {
        long addr = strtol(argv[2], NULL, 0);
        if(addr < 0 || addr > 0xff)
        {
            printf("Address must be 0x00..0xFF\n");
            fclose(f);
            return 1;
        }
        else
        {
            int prev = -1;
            clock_gettime(CLOCK_BOOTTIME, &t0);
            while (1)
            {
                usleep(1000);
                clock_gettime(CLOCK_BOOTTIME, &now);
                double t = (now.tv_sec - t0.tv_sec) + (now.tv_nsec - t0.tv_nsec) / 1e9;
                int v = quick_poll(fileno(f),addr);
                if(v == -1)
                {
                    fclose(f);
                    return 1;
                }
                if(v != prev)
                {
                    printf("%6.1f: ", t);
                    if(prev == -1)
                        printf("start: %02X\n",v);
                    else
                        printf("%02X -> %02X\n",prev,v);
                    fflush(stdout);
                    prev = v;
                }
            }
        }
    }
    uint8_t prev[256], cur[256];
    static const uint8_t ignore[256] = { [0xDA] = 1, [0xDB] = 1, [0xDC] = 1, [0xF1] = 1,[0xD6] = 1};
    static const char *b0b[8] = {"HYMS","HDME","HGMF","SWCS","IPEN","DCRC","CREC","SGCR"};
    setvbuf(f, NULL, _IONBF, 0);
    if(fread(prev,1, 256, f) != 256)
    {
        printf("Error reading of file\n");
        fclose(f);
        return 1;
    }
    clock_gettime(CLOCK_BOOTTIME, &t0);
    while (1)
    {
        usleep(200000);
        if (fseek(f, 0, SEEK_SET) != 0)
            break;
        if (fread(cur, 1, 256, f) != 256)
            continue;
        for(unsigned int i = 0; i < 256; i++)
        {
            if(cur[i] != prev[i])
            {
                clock_gettime(CLOCK_BOOTTIME, &now);
                if(ignore[i])
                    continue;
                double t = (now.tv_sec - t0.tv_sec) + (now.tv_nsec - t0.tv_nsec) / 1e9;
                const ec_field_t * fl = field_find(i);
                if(fl)
                {
                    if (fl->addr == 0xa3 && (cur[fl->addr] & 7) != 3)
                        printf("OS type: %d (not Win7+)\n", cur[fl->addr] & 7);
                    if(fl->addr == 0xbe && (cur[fl->addr] & 1) == 0)
                        printf("Battery is not connected!\n");
                    if (fl->addr == 0x0b)
                    {
                        for (int b = 0; b < 8; ++b)
                        {
                            if ((cur[0x0b] >> b) & 1)
                                printf("%s (bit %d)\n", b0b[b], b);
                        }
                    }
                    if(fl->is_flags)
                    {
                        printf("%6.1f s  %s: ", t, fl->name);
                        print_bin(prev[fl->addr]);
                        printf(" -> ");
                        print_bin(cur[fl->addr]);
                        printf("\n");
                    }
                    else
                    {
                        int pv = fl->is_signed ? (int16_t)field_value(prev, fl) : (int)field_value(prev, fl);
                        int cv = fl->is_signed ? (int16_t)field_value(cur, fl)  : (int)field_value(cur, fl);
                        printf("%6.1f s, %s: %d -> %d %s.\n", t, fl->name, pv, cv, fl->unit);
                    }
                    fflush(stdout);
                    i = fl->addr + fl->len - 1;   /* перескочить остаток поля */
                    continue;
                }
                printf("%6.1f s, 0x%02X: %02X -> %02X  bits. ", t, i, prev[i], cur[i]);
                print_bin(prev[i]); printf(" -> ");
                print_bin(cur[i]);  printf("  xor ");
                print_bin(cur[i] ^ prev[i]);
                printf("\n");
                fflush(stdout);
            }
        }
        memcpy(prev, cur, 256);
    }
    fclose(f);
    return 0;
}
void print_bin(uint8_t binary)
{
    for(int i = 7; i >= 0; i--)
        putchar('0' + ((binary >> i) & 1));
}
int quick_poll(int fd, unsigned char addr)
{
    unsigned char buf = 0;
    ssize_t r = pread(fd,&buf,1,addr);
    if(r != 1)
    {
        printf("Error of reading.\n");
        return -1;
    };
    return buf;
}
