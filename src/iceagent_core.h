#ifndef ICEAGENT_CORE_H
#define ICEAGENT_CORE_H

#include "ypoll.h"
#include "iceagent_json.h"

#include <sys/types.h>
#include <string>
#include <vector>
#include <map>

// Listener for the IceAgent core IPC channel. All callbacks are issued from
// the window manager's main loop while the core process is alive.
class IceAgentCoreListener {
public:
    virtual void coreConnected() = 0;
    virtual void coreDisconnected(int reason) = 0;
    virtual void coreResponse(long id, const IceAgentFrame& frame, const std::string& method) = 0;
    virtual void coreEvent(const IceAgentFrame& frame) = 0;
    virtual void coreError(const std::string& message) = 0;
protected:
    virtual ~IceAgentCoreListener() {}
};

// IceAgentCore: spawns the Node/TS core as a child process over a stdio
// pipe pair, speaks the line-delimited JSON protocol, and dispatches parsed
// frames to the listener. The core process is kept alive for the lifetime of
// the window manager session; the WM does not speak the protocol over a
// network socket.
class IceAgentCore :
    public YPollBase,
    public YPidWaiter
{
public:
    IceAgentCore();
    virtual ~IceAgentCore();

    void setListener(IceAgentCoreListener* listener) { fListener = listener; }

    // Launch the core. commandLine is split on whitespace into an argv vector;
    // appRoot is passed as the --app-root argument. Returns false when the
    // child process could not be spawned.
    bool start(const std::string& commandLine, const std::string& appRoot);
    // Terminate the child and close both pipes.
    void stop();
    bool isRunning() const { return fRunning; }

    // High-level P1 convenience calls.
    void appInfo();
    void listProviders();
    void listSessions();
    void sendMessage(const std::string& text);
    // P1/P2 session calls.
    void openSession(const std::string& sessionId);
    void requestSnapshot(const std::string& sessionId);

    // P2 model / run / approval / compaction calls.
    void listModels();
    void selectModel(const std::string& providerId, const std::string& modelId);
    void stopRun();
    void compactContext(const std::string& instructions);
    void respondApproval(const std::string& id, bool allowed);

private:
    // YPollBase
    virtual void notifyRead();
    virtual bool forRead() { return fReadFd >= 0; }

    // YPidWaiter
    virtual void waitCompleted(int pid, int status);

    void drainRead();
    void writeAll(const char* buf, int len);
    void writeLine(const std::string& line);
    void closeChild();
    static void splitCommandLine(const std::string& cmd,
                                 std::vector<std::string>& argv);
    long sendRequest(const std::string& method);

    IceAgentCoreListener* fListener;
    IceAgentLineBuffer fLines;
    std::map<long, std::string> fMethodByRequest;
    long fNextId;
    pid_t fPid;
    int fReadFd;
    int fWriteFd;
    bool fRunning;
    std::string fAppRoot;
};

#endif

// vim: set sw=4 ts=4 et:
