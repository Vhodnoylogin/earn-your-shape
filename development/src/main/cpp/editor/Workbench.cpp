#include "living_physique/Workbench.hpp"
#include "protocol/Protocol.hpp"

namespace lp {
using config::Json;
using detail::require;

std::string workbenchRequest(std::string_view request) noexcept {
    try {
        require(request.size() <= config::maxBytes, "Request exceeds 1 MiB");
        const auto output = editor::dispatch(Json::parse(request), request.size()).dump();
        require(output.size() <= 2 * config::maxBytes, "Response exceeds 2 MiB");
        return output;
    } catch (const std::exception& error) {
        try {
            return Json{{"schema", 1}, {"ok", false}, {"error", std::string(error.what()).substr(0, 512)}}.dump();
        } catch (...) {
            return R"({"schema":1,"ok":false,"error":"Workbench allocation failure"})";
        }
    } catch (...) {
        return R"({"schema":1,"ok":false,"error":"Unknown workbench failure"})";
    }
}
} // namespace lp

namespace {
std::string response;
constexpr char emergency[] = R"({"schema":1,"ok":false,"error":"Workbench transport failure"})";
bool transportFailed{};
}
extern "C" const char* lp_request(const char* request, std::size_t size) noexcept {
    try {
        transportFailed = false;
        if (!request) response = lp::workbenchRequest({});
        else response = lp::workbenchRequest({request, size});
        return response.c_str();
    } catch (...) {
        transportFailed = true;
        return emergency;
    }
}
extern "C" std::size_t lp_response_size() noexcept {
    return transportFailed ? sizeof(emergency) - 1 : response.size();
}
