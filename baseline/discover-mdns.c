// SPDX-License-Identifier: GPL-3.0-or-later
#include "discover.h"
#include "errors.h"
#include "mdns.h"

#include <poll.h>
#include <stdbool.h>
#include <strings.h>
#include <time.h>

enum { INSTANCE_LIMIT = 16 };

struct instances {
    char names[INSTANCE_LIMIT][256];
    size_t count;
};

struct lookup {
    const char *name;
    mdns_record_type_t type;
    char target[256];
    struct in_addr ipv4;
    uint16_t port;
    bool found;
    struct instances *instances;
};

static int receive_record(int socket, const struct sockaddr *source, size_t source_length,
                          mdns_entry_type_t entry, uint16_t id, uint16_t type, uint16_t dns_class,
                          uint32_t ttl, const void *data, size_t size, size_t name_offset,
                          size_t name_length, size_t offset, size_t length, void *context)
{
    struct lookup *lookup = context;
    if (type != lookup->type || entry == MDNS_ENTRYTYPE_QUESTION || ttl == 0 ||
        (dns_class & 0x7fff) != MDNS_CLASS_IN)
        return 0;

    char owner_buffer[256];
    mdns_string_t owner = mdns_string_extract(data, size, &name_offset, owner_buffer, sizeof(owner_buffer));
    if (owner.length != strlen(lookup->name) || !owner.str ||
        strncasecmp(owner.str, lookup->name, owner.length) != 0)
        return 0;

    if (type == MDNS_RECORDTYPE_A) {
        struct sockaddr_in address;
        mdns_record_parse_a(data, size, offset, length, &address);
        lookup->ipv4 = address.sin_addr;
        lookup->found = address.sin_addr.s_addr != INADDR_ANY;
        return lookup->found;
    }

    mdns_string_t target;
    if (type == MDNS_RECORDTYPE_PTR) {
        target = mdns_record_parse_ptr(data, size, offset, length, lookup->target, sizeof(lookup->target));
    } else {
        mdns_record_srv_t service = mdns_record_parse_srv(data, size, offset, length,
                                                        lookup->target, sizeof(lookup->target));
        lookup->port = service.port;
        if (service.port == 0)
            return 0;
        target = service.name;
    }
    if (!target.str || target.length == 0 || target.length >= sizeof(lookup->target))
        return 0;

    lookup->target[target.length] = '\0';
    if (lookup->instances) {
        struct instances *instances = lookup->instances;
        for (size_t i = 0; i < instances->count; ++i)
            if (strcasecmp(instances->names[i], lookup->target) == 0)
                return 0;
        if (instances->count < INSTANCE_LIMIT)
            strcpy(instances->names[instances->count++], lookup->target);
        return 0;
    }
    lookup->found = true;
    return 1;
}

static int64_t ticks_ms(void)
{
    struct timespec time;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return (int64_t)time.tv_sec * 1000 + time.tv_nsec / 1000000;
}

static bool query(int socket, struct lookup *lookup, int64_t limit)
{
    char buffer[2048];
    struct pollfd poll_socket = {.fd = socket, .events = POLLIN};
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (mdns_query_send(socket, lookup->type, lookup->name, strlen(lookup->name),
                            buffer, sizeof(buffer), 0) < 0)
            return false;

        int64_t deadline = ticks_ms() + 1200;
        if (limit && limit < deadline)
            deadline = limit;
        for (int64_t remaining; (remaining = deadline - ticks_ms()) > 0;) {
            if (poll(&poll_socket, 1, (int)remaining) <= 0)
                break;
            mdns_query_recv(socket, buffer, sizeof(buffer), receive_record, lookup, 0);
            if (lookup->found)
                return true;
        }
        if (lookup->instances && lookup->instances->count > 0)
            return true;
        if (limit && ticks_ms() >= limit)
            break;
    }
    return false;
}

void gs_discover_server(char *address, unsigned short *port)
{
    address[0] = '\0';
    gs_error = "No IPv4 GameStream host responded to mDNS discovery";
    struct sockaddr_in local = {.sin_family = AF_INET};
    int socket = mdns_socket_open_ipv4(&local);
    if (socket < 0)
        return;

    struct lookup service = {.type = MDNS_RECORDTYPE_PTR, .name = "_nvstream._tcp.local."};
    struct lookup target = {.type = MDNS_RECORDTYPE_SRV, .name = service.target};
    struct lookup host = {.type = MDNS_RECORDTYPE_A, .name = target.target};
    if (query(socket, &service, 0) && query(socket, &target, 0) && query(socket, &host, 0) &&
        inet_ntop(AF_INET, &host.ipv4, address, INET_ADDRSTRLEN)) {
        *port = target.port;
        gs_error = NULL;
    }
    mdns_socket_close(socket);
}

int gs_discover_hosts(struct gs_discovered_host *hosts, size_t capacity)
{
    struct sockaddr_in local = {.sin_family = AF_INET};
    int socket = mdns_socket_open_ipv4(&local);
    if (socket < 0)
        return -1;

    struct instances instances = {0};
    struct lookup service = {
        .type = MDNS_RECORDTYPE_PTR, .name = "_nvstream._tcp.local.", .instances = &instances
    };
    int64_t limit = ticks_ms() + 6500;
    query(socket, &service, limit);

    size_t count = 0;
    for (size_t i = 0; i < instances.count && count < capacity && ticks_ms() < limit; ++i) {
        struct lookup target = {.type = MDNS_RECORDTYPE_SRV, .name = instances.names[i]};
        if (!query(socket, &target, limit))
            continue;
        struct lookup address = {.type = MDNS_RECORDTYPE_A, .name = target.target};
        if (!query(socket, &address, limit))
            continue;
        struct gs_discovered_host entry = {.port = target.port};
        if (!inet_ntop(AF_INET, &address.ipv4, entry.address, sizeof(entry.address)))
            continue;
        size_t end = strcspn(target.target, ".");
        if (end >= sizeof(entry.name))
            end = sizeof(entry.name) - 1;
        for (size_t j = 0; j < end; ++j) {
            unsigned char byte = target.target[j];
            entry.name[j] = byte < 32 || byte == 127 ? ' ' : (char)byte;
        }
        hosts[count++] = entry;
    }
    mdns_socket_close(socket);
    return (int)count;
}
