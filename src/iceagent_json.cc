/*
 * IceWM
 *
 * IceAgent JSON frame parsing and request building (cJSON wrapper).
 */

#include "config.h"
#include "iceagent_json.h"

#include "cJSON.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

// ---------------------------------------------------------------------------
// IceAgentLineBuffer
// ---------------------------------------------------------------------------

void IceAgentLineBuffer::feed(const char* data, int len)
{
    if (data == nullptr || len <= 0)
        return;
    fBuf.append(data, static_cast<size_t>(len));
}

bool IceAgentLineBuffer::popLine(std::string& out)
{
    size_t nl = fBuf.find('\n');
    if (nl == std::string::npos)
        return false;

    out.assign(fBuf, 0, nl);
    // Strip a trailing '\r' in case the core ever emits CRLF.
    if (!out.empty() && out.back() == '\r')
        out.pop_back();
    fBuf.erase(0, nl + 1);
    return true;
}

void IceAgentLineBuffer::clear()
{
    fBuf.clear();
}

// ---------------------------------------------------------------------------
// IceAgentJson accessors
// ---------------------------------------------------------------------------

bool IceAgentJson::isObject() const  { return fNode && cJSON_IsObject(fNode); }
bool IceAgentJson::isArray() const  { return fNode && cJSON_IsArray(fNode); }
bool IceAgentJson::isString() const { return fNode && cJSON_IsString(fNode); }
bool IceAgentJson::isNumber() const { return fNode && cJSON_IsNumber(fNode); }
bool IceAgentJson::isBool() const   { return fNode && cJSON_IsBool(fNode); }

IceAgentJson IceAgentJson::object(const char* key) const
{
    if (!fNode || key == nullptr)
        return IceAgentJson();
    return IceAgentJson(cJSON_GetObjectItemCaseSensitive(fNode, key));
}

IceAgentJson IceAgentJson::item(int index) const
{
    if (!fNode)
        return IceAgentJson();
    return IceAgentJson(cJSON_GetArrayItem(fNode, index));
}

int IceAgentJson::arraySize() const
{
    return fNode ? cJSON_GetArraySize(fNode) : 0;
}

std::string IceAgentJson::asString() const
{
    if (!fNode || !cJSON_IsString(fNode))
        return std::string();
    const char* v = cJSON_GetStringValue(fNode);
    return v ? std::string(v) : std::string();
}

std::string IceAgentJson::dump() const
{
    if (!fNode)
        return std::string();
    char* printed = cJSON_PrintUnformatted(fNode);
    if (printed == nullptr)
        return std::string();
    std::string out(printed);
    std::free(printed);
    return out;
}

std::string IceAgentJson::getString(const char* key) const
{
    IceAgentJson child = object(key);
    return child.asString();
}

int IceAgentJson::getInt(const char* key, int fallback) const
{
    IceAgentJson child = object(key);
    if (!child.fNode || !cJSON_IsNumber(child.fNode))
        return fallback;
    return child.fNode->valueint;
}

double IceAgentJson::getDouble(const char* key, double fallback) const
{
    IceAgentJson child = object(key);
    if (!child.fNode || !cJSON_IsNumber(child.fNode))
        return fallback;
    return child.fNode->valuedouble;
}

bool IceAgentJson::getBool(const char* key, bool fallback) const
{
    IceAgentJson child = object(key);
    if (!child.fNode || !cJSON_IsBool(child.fNode))
        return fallback;
    return cJSON_IsTrue(child.fNode);
}

// ---------------------------------------------------------------------------
// IceAgentFrame
// ---------------------------------------------------------------------------

IceAgentFrame::~IceAgentFrame()
{
    if (root != nullptr)
        cJSON_Delete(root);
}

static std::string nodeIdToString(cJSON* node)
{
    if (node == nullptr)
        return std::string();
    if (cJSON_IsString(node)) {
        const char* v = cJSON_GetStringValue(node);
        return v ? std::string(v) : std::string();
    }
    if (cJSON_IsNumber(node)) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%d", node->valueint);
        return std::string(buf);
    }
    return std::string();
}

bool IceAgentParser::parseFrame(const std::string& line, IceAgentFrame& frame)
{
    if (frame.root != nullptr) {
        cJSON_Delete(frame.root);
        frame.root = nullptr;
    }
    frame.kind = IceAgentFrameNone;
    frame.id.clear();
    frame.result = IceAgentJson();
    frame.error = IceAgentJson();
    frame.event = IceAgentJson();

    if (line.empty())
        return false;

    cJSON* root = cJSON_Parse(line.c_str());
    if (root == nullptr)
        return false;

    frame.root = root;

    cJSON* event = cJSON_GetObjectItemCaseSensitive(root, "event");
    if (event != nullptr && cJSON_IsObject(event)) {
        frame.kind = IceAgentFrameEvent;
        frame.event = IceAgentJson(event);
        return true;
    }

    cJSON* id = cJSON_GetObjectItemCaseSensitive(root, "id");
    if (id != nullptr) {
        frame.kind = IceAgentFrameResponse;
        frame.id = nodeIdToString(id);
        cJSON* result = cJSON_GetObjectItemCaseSensitive(root, "result");
        cJSON* error = cJSON_GetObjectItemCaseSensitive(root, "error");
        if (result != nullptr)
            frame.result = IceAgentJson(result);
        if (error != nullptr)
            frame.error = IceAgentJson(error);
        return true;
    }

    // Unknown envelope: leave it as None but keep the parsed tree for logging.
    frame.kind = IceAgentFrameNone;
    return true;
}

// ---------------------------------------------------------------------------
// IceAgentBuilder
// ---------------------------------------------------------------------------

IceAgentBuilder::IceAgentBuilder(long id, const std::string& method)
{
    fRoot = cJSON_CreateObject();
    cJSON_AddNumberToObject(fRoot, "id", static_cast<double>(id));
    cJSON_AddStringToObject(fRoot, "method", method.c_str());
    fParams = cJSON_AddObjectToObject(fRoot, "params");
}

IceAgentBuilder::~IceAgentBuilder()
{
    if (fRoot != nullptr)
        cJSON_Delete(fRoot);
}

void IceAgentBuilder::paramString(const char* key, const std::string& value)
{
    cJSON_AddStringToObject(fParams, key, value.c_str());
}

void IceAgentBuilder::paramInt(const char* key, int value)
{
    cJSON_AddNumberToObject(fParams, key, static_cast<double>(value));
}

void IceAgentBuilder::paramBool(const char* key, bool value)
{
    cJSON_AddBoolToObject(fParams, key, value ? true : false);
}

std::string IceAgentBuilder::build() const
{
    char* printed = cJSON_PrintUnformatted(fRoot);
    if (printed == nullptr)
        return std::string();
    std::string out(printed);
    std::free(printed);
    return out;
}

// vim: set sw=4 ts=4 et:
