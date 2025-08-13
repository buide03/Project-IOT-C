#include "sys_monitor.h"
#include <unistd.h>

int main() {
    CPUStats cpu;
    MemStats mem;
    NetStats net;
    StorageStats storage;
    SystemStats sys;

    // Chạy vòng lặp giám sát mỗi 5 giây
    while (1) {
        // Lấy thông tin CPU
        get_cpu_stats(&cpu);
        log_cpu_stats(cpu);

        // Lấy thông tin RAM
        get_mem_stats(&mem);
        log_mem_stats(mem);

        // Lấy thông tin mạng 
        get_net_stats(&net, "wlp2s0");
        log_net_stats(net);

        // Lấy thông tin lưu trữ 
        get_storage_stats(&storage, "mmcblk0");
        log_storage_stats(storage);

        // Lấy thông tin hệ thống
        get_system_stats(&sys);
        log_system_stats(sys);

        // Kiểm tra cảnh báo
        check_alerts(cpu, mem);

        printf("-----------------------------------------------------\n");

        sleep(5); 
    }

    return 0;
}
