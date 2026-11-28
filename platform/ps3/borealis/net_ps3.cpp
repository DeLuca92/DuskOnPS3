// borealis::net (include/borealis/net.hpp) on the PS3: networking unavailable.
//
// Upstream's net.cpp is built on getaddrinfo/sockaddr_storage/eventfd, which the PS3 SDK does not
// offer in that form, and the PS3 build starts no network service; Dusklight's online features are
// off. This is upstream's own Switch behaviour, as DuskOnVita also chose (patches/borealis/0001):
// available() is false, every socket request fails at once, and no event is ever delivered.
// Endpoint parsing is not needed by anything that runs without a network and reports no endpoint.
#include "borealis/net.hpp"

namespace borealis::net {

struct Context::Impl {};

Context::Context(ContextOptions) : m_impl(std::make_unique<Impl>()) {}
Context::~Context() = default;

SocketId Context::connect(std::string_view, StreamOptions, void*) { return 0; }

Context::BindResult Context::listen(std::string_view, ListenOptions, void*) {
    return BindResult{0, {}, Error::Network, "networking unavailable on the PS3"};
}

Context::BindResult Context::open_datagram(std::string_view, DatagramOptions, void*) {
    return BindResult{0, {}, Error::Network, "networking unavailable on the PS3"};
}

SocketId Context::resolve(std::string_view, void*) { return 0; }
SendResult Context::send(SocketId, std::span<const std::byte>) { return SendResult::NotOpen; }
SendResult Context::send_to(SocketId, std::string_view, std::span<const std::byte>) { return SendResult::NotOpen; }
void Context::set_user_data(SocketId, void*) {}
std::optional<Stats> Context::stats(SocketId) const { return std::nullopt; }
void Context::close(SocketId) {}
bool Context::poll(Event&) { return false; }

bool available() noexcept { return false; }

std::optional<ParsedEndpoint> parse_endpoint(std::string_view) { return std::nullopt; }

std::string format_endpoint(const ParsedEndpoint& endpoint) {
    return endpoint.host + ":" + std::to_string(endpoint.port);
}

}  // namespace borealis::net
