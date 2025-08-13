#include "sys_monitor.h"
#include <unistd.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>

//LOGGING
void log_event(const char *msg) {
    FILE *fp = fopen(LOG_FILE, "a");
    if (!fp) return;
    time_t now = time(NULL);
    char tbuf[32];
    strftime(tbuf, sizeof(tbuf), "%Y-%m-%d %H:%M:%S", localtime(&now));
    fprintf(fp, "[%s] %s\n", tbuf, msg);
    fclose(fp);
}

//CPU
static unsigned long long last_user[MAX_CORES+1], last_user_low[MAX_CORES+1], last_sys[MAX_CORES+1], last_idle[MAX_CORES+1];

static void get_cpu_usage_all(CPUStats *cpu) {
    FILE *fp = fopen("/proc/stat", "r");
    if (!fp) return;

    char line[256];
    int core_index = 0;
    while (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, "cpu", 3) == 0) {
            unsigned long long user, user_low, sys, idle;
            sscanf(line, "%*s %llu %llu %llu %llu", &user, &user_low, &sys, &idle);

            unsigned long long prev_user = last_user[core_index];
            unsigned long long prev_user_low = last_user_low[core_index];
            unsigned long long prev_sys = last_sys[core_index];
            unsigned long long prev_idle = last_idle[core_index];

            if (prev_user != 0) {
                unsigned long long total = (user - prev_user) + (user_low - prev_user_low) + (sys - prev_sys);
                unsigned long long total_all = total + (idle - prev_idle);
                float percent = (total_all > 0) ? (total * 100.0 / total_all) : 0;

                if (core_index == 0) cpu->cpu_usage_total = percent;
                else cpu->cpu_usage_per_core[core_index-1] = percent;
            }

            last_user[core_index] = user;
            last_user_low[core_index] = user_low;
            last_sys[core_index] = sys;
            last_idle[core_index] = idle;

            core_index++;
        } else break;
    }
    cpu->num_cores = core_index - 1;
    fclose(fp);
}

static void get_cpu_freq(CPUStats *cpu) {
    for (int i = 0; i < cpu->num_cores; i++) {
        char path[128];
        snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq", i);
        FILE *fp = fopen(path, "r");
        if (fp) {
            unsigned long freq_khz;
            fscanf(fp, "%lu", &freq_khz);
            cpu->cpu_freq[i] = freq_khz / 1000.0;
            fclose(fp);
        } else {
            cpu->cpu_freq[i] = 0;
        }
    }
}

static float get_cpu_temp_only() {
    FILE *fp = fopen("/sys/class/thermal/thermal_zone0/temp", "r");
    if (!fp) return -1;
    int temp_milli;
    fscanf(fp, "%d", &temp_milli);
    fclose(fp);
    return temp_milli / 1000.0;
}

static void get_top_cpu_processes(CPUStats *cpu) {
    FILE *fp = popen("ps -eo pid,comm,pcpu --sort=-pcpu | head -n 6", "r");
    if (!fp) return;
    char line[256];
    fgets(line, sizeof(line), fp);
    int count = 0;
    while (fgets(line, sizeof(line), fp) && count < MAX_TOP_PROC) {
        sscanf(line, "%d %63s %f",
               &cpu->top_cpu_processes[count].pid,
               cpu->top_cpu_processes[count].name,
               &cpu->top_cpu_processes[count].cpu_percent);
        count++;
    }
    pclose(fp);
}

void get_cpu_stats(CPUStats *cpu) {
    get_cpu_usage_all(cpu);
    get_cpu_freq(cpu);
    cpu->cpu_temp = get_cpu_temp_only();
    get_top_cpu_processes(cpu);
}

void log_cpu_stats(CPUStats cpu) {
    char buffer[1024];
    int len = snprintf(buffer, sizeof(buffer), "CPU Total: %.2f%% | Temp: %.2f°C | Cores: %d\n",
                       cpu.cpu_usage_total, cpu.cpu_temp, cpu.num_cores);
    for (int i = 0; i < cpu.num_cores; i++) {
        len += snprintf(buffer+len, sizeof(buffer)-len, " Core%d: %.2f%% @ %.0f MHz\n",
                        i, cpu.cpu_usage_per_core[i], cpu.cpu_freq[i]);
    }
    len += snprintf(buffer+len, sizeof(buffer)-len, "Top %d CPU processes:\n", MAX_TOP_PROC);
    for (int i = 0; i < MAX_TOP_PROC; i++) {
        len += snprintf(buffer+len, sizeof(buffer)-len, "  PID %d (%s) - %.2f%%\n",
                        cpu.top_cpu_processes[i].pid,
                        cpu.top_cpu_processes[i].name,
                        cpu.top_cpu_processes[i].cpu_percent);
    }
    puts(buffer);
    log_event(buffer);
}                                                                                                                                                                                                                                           
//RAM
static void get_mem_info(MemStats *mem) {
    FILE *fp = fopen("/proc/meminfo", "r");
    if (!fp) return;

    memset(mem, 0, sizeof(*mem));

    char key[32];
    unsigned long value;
    char unit[16];

    while (fscanf(fp, "%31s %lu %15s", key, &value, unit) == 3) {
        if (strcmp(key, "MemTotal:") == 0) mem->ram_total_kb = value;
        else if (strcmp(key, "MemFree:") == 0) mem->ram_free_kb = value;
        else if (strcmp(key, "SwapTotal:") == 0) mem->swap_total_kb = value;
        else if (strcmp(key, "SwapFree:") == 0) mem->swap_used_kb = mem->swap_total_kb - value;
        else if (strcmp(key, "Cached:") == 0) mem->cache_kb = value;
    }
    fclose(fp);
    mem->ram_used_kb = mem->ram_total_kb - mem->ram_free_kb;
}

static void get_top_mem_processes(MemStats *mem) {
    FILE *fp = popen("ps -eo pid,comm,pmem --sort=-pmem | head -n 6", "r");
    if (!fp) return;
    char line[256];
    fgets(line, sizeof(line), fp);
    int count = 0;
    while (fgets(line, sizeof(line), fp) && count < MAX_TOP_PROC) {
        sscanf(line, "%d %63s %f",
               &mem->top_mem_processes[count].pid,
               mem->top_mem_processes[count].name,
               &mem->top_mem_processes[count].mem_percent);
        count++;
    }
    pclose(fp);
}

void get_mem_stats(MemStats *mem) {
    get_mem_info(mem);
    get_top_mem_processes(mem);
}

void log_mem_stats(MemStats mem) {
    char buffer[1024];
    int len = snprintf(buffer, sizeof(buffer),
                       "RAM: Used: %lu KB | Free: %lu KB | Swap: %lu/%lu KB | Cache: %lu KB\n",
                       mem.ram_used_kb, mem.ram_free_kb,
                       mem.swap_used_kb, mem.swap_total_kb,
                       mem.cache_kb);
    len += snprintf(buffer+len, sizeof(buffer)-len, "Top %d RAM processes:\n", MAX_TOP_PROC);
    for (int i = 0; i < MAX_TOP_PROC; i++) {
        len += snprintf(buffer+len, sizeof(buffer)-len, "  PID %d (%s) - %.2f%%\n",
                        mem.top_mem_processes[i].pid,
                        mem.top_mem_processes[i].name,
                        mem.top_mem_processes[i].mem_percent);
    }
    puts(buffer);
    log_event(buffer);
}

//Network 
static unsigned long long last_rx_bytes = 0, last_tx_bytes = 0;
static time_t last_net_time = 0;

void get_net_stats(NetStats *net, const char *iface) {
    strncpy(net->iface, iface, sizeof(net->iface));
    FILE *fp = fopen("/proc/net/dev", "r");
    if (!fp) return;
    char line[256];
    while (fgets(line, sizeof(line), fp)) {
        if (strstr(line, iface)) {
            unsigned long long rx, tx;
            sscanf(line, "%*s %llu %*u %*u %*u %*u %*u %*u %*u %llu",
                   &rx, &tx);
            time_t now = time(NULL);
            if (last_net_time != 0) {
                double interval = difftime(now, last_net_time);
                net->rx_speed_kb = (rx - last_rx_bytes) / 1024.0 / interval;
                net->tx_speed_kb = (tx - last_tx_bytes) / 1024.0 / interval;
            }
            last_rx_bytes = rx;
            last_tx_bytes = tx;
            last_net_time = now;
            net->rx_bytes_total = rx;
            net->tx_bytes_total = tx;
            break;
        }
    }
    fclose(fp);

    // IP address
    char cmd[256];
    snprintf(cmd, sizeof(cmd),
         "ip addr show %s | grep 'inet ' | awk '{print $2}'", iface);

    FILE *ipf = popen(cmd, "r");
    if (ipf) {
    fgets(net->ip_addr, sizeof(net->ip_addr), ipf);
    net->ip_addr[strcspn(net->ip_addr, "\n")] = 0;
    pclose(ipf);
    }

    // Connections
    FILE *cf = popen("ss -tun | wc -l", "r");
    if (cf) {
        fscanf(cf, "%lu", &net->connections);
        pclose(cf);
    }
}

void log_net_stats(NetStats net) {
    char buffer[512];
    snprintf(buffer, sizeof(buffer),
             "Net %s: RX %.2f KB/s, TX %.2f KB/s, Total RX %lu, TX %lu, Conn %lu, IP %s\n",
             net.iface, net.rx_speed_kb, net.tx_speed_kb,
             net.rx_bytes_total, net.tx_bytes_total,
             net.connections, net.ip_addr);
    puts(buffer);
    log_event(buffer);
}
//Storage
static void get_partition_usage(StorageStats *st) {
    FILE *fp = fopen("/proc/mounts", "r");
    if (!fp) return;
    char dev[64], mount[64], fstype[32];
    st->num_partitions = 0;

    while (fscanf(fp, "%63s %63s %31s %*s %*d %*d", dev, mount, fstype) == 3) {
        if (strncmp(dev, "/dev", 4) == 0 && st->num_partitions < MAX_PARTITIONS) {
            struct statvfs fs;
            if (statvfs(mount, &fs) == 0) {
                unsigned long total = (fs.f_blocks * fs.f_frsize) / (1024 * 1024);
                unsigned long free = (fs.f_bfree * fs.f_frsize) / (1024 * 1024);
                unsigned long used = total - free;
                strncpy(st->partitions[st->num_partitions].name, mount, MAX_NAME_LEN);
                st->partitions[st->num_partitions].total_mb = total;
                st->partitions[st->num_partitions].used_mb = used;
                st->partitions[st->num_partitions].free_mb = free;
                st->num_partitions++;
            }
        }
    }
    fclose(fp);
}

static unsigned long long last_reads = 0, last_writes = 0;
static unsigned long long last_read_sectors = 0, last_write_sectors = 0;
static time_t last_disk_time = 0;

static void get_disk_stats(StorageStats *st, const char *device) {
    FILE *fp = fopen("/proc/diskstats", "r");
    if (!fp) return;
    char devname[32];
    unsigned long long reads, read_sectors, writes, write_sectors;

    while (fscanf(fp, "%*d %*d %31s %llu %*u %llu %*u %llu %*u %llu",
                  devname, &reads, &read_sectors, &writes, &write_sectors) == 5) {
        if (strcmp(devname, device) == 0) {
            time_t now = time(NULL);
            if (last_disk_time != 0) {
                double interval = difftime(now, last_disk_time);
                st->disk.read_speed_kb  = ((read_sectors - last_read_sectors) * 512) / 1024.0 / interval;
                st->disk.write_speed_kb = ((write_sectors - last_write_sectors) * 512) / 1024.0 / interval;
                unsigned long long read_ops  = reads  - last_reads;
                unsigned long long write_ops = writes - last_writes;
                st->disk.iops = (read_ops + write_ops) / interval;
            }
            last_reads = reads;
            last_writes = writes;
            last_read_sectors = read_sectors;
            last_write_sectors = write_sectors;
            last_disk_time = time(NULL);
            st->disk.reads_completed = reads;
            st->disk.writes_completed = writes;
            strncpy(st->disk.device, device, MAX_NAME_LEN);
            break;
        }
    }
    fclose(fp);
}

void get_storage_stats(StorageStats *st, const char *device) {
    get_partition_usage(st);
    get_disk_stats(st, device);
}

void log_storage_stats(StorageStats st) {
    char buffer[1024];
    int len = snprintf(buffer, sizeof(buffer), "Storage Partitions:\n");
    for (int i = 0; i < st.num_partitions; i++) {
        len += snprintf(buffer+len, sizeof(buffer)-len,
                        " %s: %luMB total, %luMB used, %luMB free\n",
                        st.partitions[i].name,
                        st.partitions[i].total_mb,
                        st.partitions[i].used_mb,
                        st.partitions[i].free_mb);
    }
    len += snprintf(buffer+len, sizeof(buffer)-len,
                    "Disk %s: Read %.2f KB/s, Write %.2f KB/s, IOPS %.2f, Reads %lu, Writes %lu\n",
                    st.disk.device, st.disk.read_speed_kb, st.disk.write_speed_kb,
                    st.disk.iops, st.disk.reads_completed, st.disk.writes_completed);
    puts(buffer);
    log_event(buffer);
}

//System
static void get_uptime(SystemStats *sys) {
    FILE *fp = fopen("/proc/uptime", "r");
    if (!fp) return;
    double up_seconds;
    fscanf(fp, "%lf", &up_seconds);
    fclose(fp);
    int hours = (int)(up_seconds / 3600);
    int minutes = ((int)up_seconds % 3600) / 60;
    int seconds = (int)up_seconds % 60;
    snprintf(sys->uptime_str, sizeof(sys->uptime_str), "%02d:%02d:%02d", hours, minutes, seconds);
}

static void get_system_time(SystemStats *sys) {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    strftime(sys->system_time_str, sizeof(sys->system_time_str), "%Y-%m-%d %H:%M:%S", t);
}

static void get_kernel_version(SystemStats *sys) {
    struct utsname uts;
    if (uname(&uts) == 0) snprintf(sys->kernel_version, sizeof(sys->kernel_version), "%s", uts.release);
}

static void get_loadavg(SystemStats *sys) {
    FILE *fp = fopen("/proc/loadavg", "r");
    if (!fp) return;
    fscanf(fp, "%lf %lf %lf", &sys->loadavg[0], &sys->loadavg[1], &sys->loadavg[2]);
    fclose(fp);
}

static void get_running_services(SystemStats *sys) {
    sys->service_count = 0;
    FILE *fp = popen("systemctl list-units --type=service --state=running --no-legend --no-pager | awk '{print $1}' | head -n 10", "r");
    if (!fp) return;
    char line[MAX_SERVICE_NAME];
    while (fgets(line, sizeof(line), fp) && sys->service_count < MAX_SERVICES) {
        line[strcspn(line, "\n")] = 0;
        strncpy(sys->services[sys->service_count].name, line, MAX_SERVICE_NAME);
        sys->service_count++;
    }
    pclose(fp);
}

void get_system_stats(SystemStats *sys) {
    get_uptime(sys);
    get_system_time(sys);
    get_kernel_version(sys);
    get_loadavg(sys);
    get_running_services(sys);
}

void log_system_stats(SystemStats sys) {
    char buffer[1024];
    int len = snprintf(buffer, sizeof(buffer),
                       "Uptime: %s | System Time: %s | Kernel: %s\n"
                       "Load Avg: %.2f, %.2f, %.2f\n"
                       "Running services (%d):\n",
                       sys.uptime_str, sys.system_time_str, sys.kernel_version,
                       sys.loadavg[0], sys.loadavg[1], sys.loadavg[2],
                       sys.service_count);
    for (int i = 0; i < sys.service_count; i++) {
        len += snprintf(buffer+len, sizeof(buffer)-len, "  %s\n", sys.services[i].name);
    }
    puts(buffer);
    log_event(buffer);
}

// Alerts
void check_alerts(CPUStats cpu, MemStats mem) {
    if (cpu.cpu_usage_total > 90.0) {
        log_event("ALERT: CPU usage > 90%");
        printf("ALERT: CPU usage > 90%%\n");
    }
    float mem_percent = (mem.ram_total_kb > 0) ? (mem.ram_used_kb * 100.0 / mem.ram_total_kb) : 0;
    if (mem_percent > 90.0) {
        log_event("ALERT: RAM usage > 90%");
        printf("ALERT: RAM usage > 90%%\n");
    }
}
