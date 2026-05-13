#include <mpv/client.h>
#include <cstdio>
#include <vector>
int main() {
    mpv_handle* mpv = mpv_create();
    mpv_initialize(mpv);
    std::vector<unsigned char> pixels(40000, 0);
    char addr[64];
    snprintf(addr, sizeof(addr), "&%p", pixels.data());
    const char* cmd[] = {"overlay-add", "1", "0", "0", addr, "0", "bgra", "100", "100", "400", nullptr};
    int res = mpv_command(mpv, cmd);
    printf("res=%d (addr=%s)\n", res, addr);
    return 0;
}
