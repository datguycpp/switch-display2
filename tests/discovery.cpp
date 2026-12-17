#include "../source/discovery.hpp"
#include <cassert>
#include <cstdlib>
int main(int argc, char** argv) {
    assert(argc == 3);
    Discovery scan;
    int port = atoi(argv[1]);
    scan.start(0xabc, 0, INADDR_LOOPBACK, port);
    for (int ms=0; ms<2900 && scan.hosts.empty(); ms+=10) {
        scan.tick(ms);
        usleep(10000);
    }
    assert(scan.hosts.size() == 1);
    auto host = scan.hosts.front();
    assert(host.ip == "127.0.0.1" && host.mouse && host.name == "Test Mac");
    assert(host.h264 == (argv[2][0] == 'H'));
    std::string prefix = "SD2!1 0000000000000abc ";
    scan.acceptReply(prefix+"J 1 duplicate", host.ip);
    for (auto tail : {"H 1 ", "H 0    ", "H 2 invalid", "X 1 invalid", "J 1 \033[2J"})
        scan.acceptReply(prefix+tail, "192.168.1.2");
    assert(scan.hosts.size() == 1);
    scan.acceptReply(prefix+"J 0 Second", "192.168.1.2");
    assert(scan.hosts.size() == 2 && !scan.hosts[1].mouse);
    scan.tick(3000);
    assert(!scan.searching());
    scan.start(0xdef, 4000, INADDR_LOOPBACK, port);
    scan.acceptReply(prefix+"J 1 Stale", host.ip);
    assert(scan.hosts.empty());
}
