#ifndef ICEAGENT_JSON_H
#define ICEAGENT_JSON_H

#include <string>

struct cJSON;

// IceAgentLineBuffer: accumulates bytes arriving on the core process stdout
// and splits them into newline-delimited JSON frames. The core writes one
// JSON object per line, terminated by '\n'; partial lines are retained until
// the terminator arrives.
class IceAgentLineBuffer {
public:
    void feed(const char* data, int len);
    // Remove the next complete line from the buffer. Returns false when no
    // complete line is available yet.
    bool popLine(std::string& out);
    void clear();

private:
    std::string fBuf;
};

// Lightweight wrapper around a cJSON node. The wrapper never owns the node it
// points at; lifetime is bounded by the owning parsed frame. Scalar values
// are copied out through accessors so callers do not need to touch cJSON.
class IceAgentJson {
public:
    IceAgentJson() : fNode(nullptr) {}
    explicit IceAgentJson(cJSON* node) : fNode(node) {}

    bool valid() const { return fNode != nullptr; }
    bool isObject() const;
    bool isArray() const;
    bool isString() const;
    bool isNumber() const;
    bool isBool() const;

    IceAgentJson object(const char* key) const;
    IceAgentJson item(int index) const;
    int arraySize() const;

    std::string getString(const char* key) const;
    std::string asString() const;
    // Serialise the node as an unformatted JSON string (empty when null).
    std::string dump() const;
    int getInt(const char* key, int fallback = 0) const;
    double getDouble(const char* key, double fallback = 0.0) const;
    bool getBool(const char* key, bool fallback = false) const;

    // Top-level node access (for iteration over arrays).
    cJSON* node() const { return fNode; }

private:
    cJSON* fNode;
};

enum IceAgentFrameKind {
    IceAgentFrameNone,
    IceAgentFrameResponse,
    IceAgentFrameEvent
};

struct IceAgentFrame {
    IceAgentFrameKind kind = IceAgentFrameNone;
    // Response id, normalised to a string (core emits either a number or a
    // string). Empty for events.
    std::string id;
    // Response payload: one of result / error may be present.
    IceAgentJson result;
    IceAgentJson error;
    // Event envelope: event.sessionId / runId / type / data.
    IceAgentJson event;

    cJSON* root = nullptr; // owned, released in the destructor

    IceAgentFrame() = default;
    ~IceAgentFrame();
    IceAgentFrame(const IceAgentFrame&) = delete;
    IceAgentFrame& operator=(const IceAgentFrame&) = delete;
};

// Protocol frame parser.
class IceAgentParser {
public:
    // Parse a single raw line. On success frame.kind is set; on failure it
    // stays None. The frame is valid until it is destroyed or reused.
    static bool parseFrame(const std::string& line, IceAgentFrame& frame);
};

// Minimal JSON request builder used to serialise outgoing requests. The
// protocol envelope is { id, method, params }; params are added as a flat
// object. The built tree is owned by the builder and released at destruction.
class IceAgentBuilder {
public:
    IceAgentBuilder(long id, const std::string& method);
    ~IceAgentBuilder();

    IceAgentBuilder(const IceAgentBuilder&) = delete;
    IceAgentBuilder& operator=(const IceAgentBuilder&) = delete;

    void paramString(const char* key, const std::string& value);
    void paramInt(const char* key, int value);
    void paramBool(const char* key, bool value);

    // Serialise the request as an unformatted JSON string.
    std::string build() const;

private:
    cJSON* fRoot;
    cJSON* fParams;
};

#endif

// vim: set sw=4 ts=4 et:
