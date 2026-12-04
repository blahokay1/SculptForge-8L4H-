// SculptForge - open source digital sculpting
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What an AI tool's tools/call arguments may be (cli/McpServer.h): only the parameters the tool lists, each of its
// type. A call the server would otherwise answer with a silent default is refused, and a number brought into range is
// said in the reply. Scripts and the console stay as lenient as before (CommandRegistry::execute).
#include "TestHarness.h"

#include "cli/McpServer.h"
#include "core/Commands.h"
#include "core/Document.h"
#include "core/Json.h"

#include <cstdio>
#include <string>

using namespace sf;

namespace {

struct Session {
    CommandRegistry reg;
    Document doc;
    int nextId = 1;

    Json rpc(const std::string& method, const std::string& params = "{}") {
        Json j;
        std::string err;
        const std::string out = handleMcpMessage(
            reg, doc, R"({"jsonrpc":"2.0","id":)" + std::to_string(nextId++) + R"(,"method":")" + method + R"(","params":)" + params + "}");
        CHECK(Json::parse(out, j, err));
        return j;
    }
    Json call(const std::string& tool, const std::string& arguments = "{}") {
        return rpc("tools/call", R"({"name":")" + tool + R"(","arguments":)" + arguments + "}");
    }
    size_t triangles() const { return doc.mesh.triangleCount(); }
};

bool failed(const Json& r) { return r["result"]["isError"].asBool(); }
std::string text(const Json& r) { return r["result"]["content"][0]["text"].asString(); }

// CHECK that the reply's text holds `part`, printing the text when it doesn't.
#define CHECK_SAYS(reply, part)                                                       \
    do {                                                                              \
        const std::string said_ = text(reply);                                        \
        if (said_.find(part) == std::string::npos) std::printf("  (%s)\n", said_.c_str()); \
        CHECK(said_.find(part) != std::string::npos);                                 \
    } while (0)

} // namespace

TEST(mcp_args_a_name_the_tool_does_not_take_is_refused) {
    Session s;
    s.call("new_sphere", R"({"subdivisions":2})");
    const size_t before = s.triangles();
    const Json r = s.call("new_sphere", R"({"subdivison":3})");
    CHECK(failed(r));
    CHECK_SAYS(r, "new_sphere has no parameter 'subdivison'");
    CHECK_SAYS(r, "subdivisions"); // (what it does take)
    CHECK(s.triangles() == before);
    const Json none = s.call("mesh_info", R"({"verbose":true})");
    CHECK(failed(none));
    CHECK_SAYS(none, "mesh_info has no parameter 'verbose' (it takes none)");
}

TEST(mcp_args_a_value_of_the_wrong_type_is_refused) {
    Session s;
    s.call("new_sphere", R"({"subdivisions":2})");
    const size_t before = s.triangles();
    const Json text_ = s.call("new_sphere", R"({"subdivisions":"3"})");
    CHECK(failed(text_));
    CHECK_SAYS(text_, "new_sphere: subdivisions must be a number");
    const Json percent = s.call("decimate", R"({"ratio":"25%"})");
    CHECK(failed(percent));
    CHECK_SAYS(percent, "decimate: ratio must be a number");
    const Json boolean = s.call("new_sphere", R"({"quad":"yes"})");
    CHECK(failed(boolean));
    CHECK_SAYS(boolean, "new_sphere: quad must be true or false");
    CHECK(s.triangles() == before);
}

TEST(mcp_args_must_be_an_object) {
    Session s;
    s.call("new_sphere", R"({"subdivisions":2})");
    const size_t before = s.triangles();
    for (const char* arguments : {"[1,2]", R"("subdivisions=3")", "3"}) {
        const Json r = s.call("new_sphere", arguments);
        CHECK(failed(r));
        CHECK_SAYS(r, "`arguments` must be an object");
    }
    CHECK(s.triangles() == before);
    CHECK(!failed(s.rpc("tools/call", R"({"name":"new_sphere"})"))); // (left out altogether: no arguments)
}

TEST(mcp_args_null_means_left_out) {
    Session s;
    const Json r = s.call("new_sphere", R"({"subdivisions":null,"quad":null})");
    CHECK(!failed(r));
    CHECK(s.triangles() == 81920); // the default, level 6
}

// As in a macro (core/Macro.cpp): a number or true / false given for a text parameter is that text, not nothing.
TEST(mcp_args_a_number_for_a_text_parameter_is_kept_as_text) {
    Session s;
    s.call("new_sphere", R"({"subdivisions":2})");
    CHECK(!failed(s.call("part_append", R"({"type":"cube","name":12})")));
    CHECK(s.doc.partCount() == 2);
    CHECK(s.doc.parts.back().name == "12");
}

TEST(mcp_args_a_number_brought_into_range_is_said) {
    Session s;
    const Json high = s.call("new_sphere", R"({"subdivisions":99})");
    CHECK(!failed(high));
    CHECK_SAYS(high, "subdivisions 99 is out of range: used 8");
    s.call("new_sphere", R"({"subdivisions":3})");
    const Json low = s.call("decimate", R"({"ratio":-2})");
    CHECK(!failed(low));
    CHECK_SAYS(low, "ratio -2 is out of range: used 0.01");
    // In range: the reply is as it was, and an earlier note doesn't linger.
    const Json fine = s.call("new_sphere", R"({"subdivisions":3})");
    CHECK(text(fine) == "Created sphere with 1280 triangles");
}

TEST(mcp_args_a_batch_with_a_bad_argument_rolls_back) {
    Session s;
    s.call("new_sphere", R"({"subdivisions":2})");
    const size_t before = s.triangles();
    const Json r = s.call("batch", R"({"commands":[{"name":"subdivide"},{"name":"subdivide","arguments":{"level":1}}]})");
    CHECK(failed(r));
    CHECK_SAYS(r, "no parameter 'level'");
    CHECK(s.triangles() == before);
}

TEST(mcp_args_the_schema_says_no_other_names) {
    Session s;
    const Json list = s.rpc("tools/list");
    size_t checked = 0;
    for (const Json& t : list["result"]["tools"].items()) {
        if (!s.reg.find(t["name"].asString())) continue; // (viewport_image, batch...: not registry commands)
        const Json& schema = t["inputSchema"];
        CHECK(schema["additionalProperties"].isBool() && !schema["additionalProperties"].asBool(true));
        ++checked;
    }
    CHECK(checked > 50);
}

TEST(mcp_args_scripts_stay_lenient) {
    CommandRegistry reg;
    Document doc;
    CHECK(reg.execute(doc, "new_sphere", {{"subdivison", 3.0}}).ok); // (a script's extra word is ignored, as before)
}
