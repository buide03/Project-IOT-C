#ifndef SYS_MONITOR_H
#define SYS_MONITOR_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_CORES 8
#define MAX_TOP_PROC 5
#define MAX_PARTITIONS 8
#define MAX_NAME_LEN 64
#define MAX_SERVICES 10
#define MAX_SERVICE_NAME 128
#define LOG_FILE "system_monitor.log"


//Struct cho CPU 
typedef struct {
    int pid;
    char name[64];
    float cpu_percent;
} ProcessCPU;

typedef struct {
    float cpu_usage_total;
    float cpu_usage_per_core[MAX_CORES];
    int num_cores;
    float cpu_freq[MAX_CORES];
    float cpu_temp;
    ProcessCPU top_cpu_processes[MAX_TOP_PROC];
} CPUStats;

//Struct cho RAM 
typedef struct {
    int pid;
    char name[64];
    float mem_percent;
} ProcessMem;

typedef struct {
    unsigned long ram_total_kb;
    unsigned long ram_used_kb;
    unsigned long ram_free_kb;
    unsigned long swap_total_kb;
    unsigned long swap_used_kb;
    unsigned long cache_kb;
    ProcessMem top_mem_processes[MAX_TOP_PROC];
} MemStats;

//Struct cho Mạng
typedef struct {
    char iface[32];
    double rx_speed_kb;
    double tx_speed_kb;
    unsigned long rx_bytes_total;
    unsigned long tx_bytes_total;
    unsigned long connections;
    char ip_addr[64];
} NetStats;

// Struct cho Lưu trữ 
typedef struct {
    char name[MAX_NAME_LEN]; 
    unsigned long total_mb;
    unsigned long used_mb;
    unsigned long free_mb;
} PartitionInfo;

typedef struct {
    char device[MAX_NAME_LEN];
    double read_speed_kb;
    double write_speed_kb;
    unsigned long reads_completed;
    unsigned long writes_completed;
    double iops;
} DiskStats;

typedef struct {
    PartitionInfo partitions[MAX_PARTITIONS];
    int num_partitions;
    DiskStats disk;
} StorageStats;

//Struct cho Hệ thống 
typedef struct {
    char name[MAX_SERVICE_NAME];
} RunningService;

typedef struct {
    char uptime_str[16];
    char system_time_str[32];
    char kernel_version[64];
    double loadavg[3];
    RunningService services[MAX_SERVICES];
    int service_count;
} SystemStats;

// Logger
void log_event(const char *msg);

// CPU
void get_cpu_stats(CPUStats *cpu);
void log_cpu_stats(CPUStats cpu);

// RAM
void get_mem_stats(MemStats *mem);
void log_mem_stats(MemStats mem);

// Network
void get_net_stats(NetStats *net, const char *iface);
void log_net_stats(NetStats net);

// Storage
void get_storage_stats(StorageStats *st, const char *device);
void log_storage_stats(StorageStats st);

// System
void get_system_stats(SystemStats *sys);
void log_system_stats(SystemStats sys);

// Alerts
void check_alerts(CPUStats cpu, MemStats mem);

#endif
