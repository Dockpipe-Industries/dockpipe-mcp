// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include "Model.hpp"

#include <pipelang/json/DocumentWriterAdapter.hpp>
#include <pipelang/json/ReaderAdapter.hpp>

#include <array>
#include <iostream>
#include <memory>
#include <string>

namespace {

constexpr std::size_t maxInputBytes = 256 << 10;

} // namespace

int main() {
    namespace source = dockpipe_mcp_acceptance::source;
    namespace json = source::PipeLang::Json;
    using Reader = pipelang::json::ReaderAdapter<json::JsonReader, json::JsonReadLimits, json::JsonNode, json::JsonKind>;
    using Output = pipelang::json::DocumentValueOutputAdapter<json::JsonValueOutput, json::JsonNode>;

    std::string input;
    std::array<char, 4096> chunk;
    while (std::cin.read(chunk.data(), chunk.size()) || std::cin.gcount() > 0) {
        const auto size = static_cast<std::size_t>(std::cin.gcount());
        if (size > maxInputBytes - input.size()) {
            std::cerr << "MCP descriptor inventory exceeds the input limit\n";
            return 2;
        }
        input.append(chunk.data(), size);
    }
    if (!std::cin.eof() || std::cin.bad()) {
        std::cerr << "Could not read the MCP descriptor inventory\n";
        return 2;
    }

    auto reader = std::make_shared<Reader>();
    auto output = std::make_shared<Output>(reader->nativeReader(), 1);
    source::Dockpipe::Mcp::Acceptance::DescriptorContract contract(reader, output);
    const auto result = contract.Compare(pipelang::model::ByteBuffer::FromUtf8(input), {});
    if (!result.is_success()) {
        std::cerr << "Invalid MCP descriptor inventory: " << result.error() << '\n';
        return 2;
    }

    const auto& differences = result.value();
    for (std::int64_t index = 0; index < differences.count(); ++index)
        std::cerr << differences.at(index) << '\n';
    return differences.count() == 0 ? 0 : 1;
}
