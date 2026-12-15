/*
 * IceWM
 *
 * IceAgent core IPC client: spawns the Node/TS core over stdio pipes and
 * exchanges line-delimited JSON frames.
 */

#include "config.h"
#include "iceagent_core.h"
#include "yapp.h"

#include <unistd.h>
#include <sys/wait.h>
#include <sys/types.h>
#include <fcntl.h>
#include <signal.h>
#include <errno.h>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <vector>

namespace {

void setNonBlocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0)
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

} // namespace

IceAgentCore::IceAgentCore():
    fListener(nullptr),
    fLines(),
    fNextId(1),
    fPid(-1),
    fReadFd(-1),
    fWriteFd(-1),
    fRunning(false)
{
}

IceAgentCore::~IceAgentCore()
{
    stop();
}

void IceAgentCore::splitCommandLine(const std::string& cmd,
                                    std::vector<std::string>& argv)
{
    argv.clear();
    size_t i = 0;
    while (i < cmd.size()) {
        while (i < cmd.size() && (cmd[i] == ' ' || cmd[i] == '\t'))
            ++i;
        size_t start = i;
        while (i < cmd.size() && cmd[i] != ' ' && cmd[i] != '\t')
            ++i;
        if (i > start)
            argv.push_back(cmd.substr(start, i - start));
    }
}

bool IceAgentCore::start(const std::string& commandLine, const std::string& appRoot)
{
    if (fRunning)
        return true;

    std::vector<std::string> args;
    splitCommandLine(commandLine, args);
    if (args.empty()) {
        if (fListener)
            fListener->coreError("IceAgent core command is empty");
        return false;
    }
    fAppRoot = appRoot;
    args.push_back("--app-root");
    args.push_back(appRoot);

    int outPipe[2]; // core stdout -> parent
    int inPipe[2];  // parent -> core stdin
    if (pipe(outPipe) == -1 || pipe(inPipe) == -1) {
        close(outPipe[0]); close(outPipe[1]);
        close(inPipe[0]); close(inPipe[1]);
        if (fListener)
            fListener->coreError("IceAgent: cannot create pipes");
        return false;
    }

    pid_t pid = fork();
    if (pid == -1) {
        close(outPipe[0]); close(outPipe[1]);
        close(inPipe[0]); close(inPipe[1]);
        if (fListener)
            fListener->coreError("IceAgent: fork failed");
        return false;
    }

    if (pid == 0) { // child
        close(outPipe[0]);
        close(inPipe[1]);

        dup2(outPipe[1], STDOUT_FILENO);
        dup2(inPipe[0], STDIN_FILENO);
        close(outPipe[1]);
        close(inPipe[0]);

        std::vector<char*> argv;
        argv.reserve(args.size() + 1);
        for (const std::string& a : args)
            argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);

        execvp(argv[0], argv.data());
        _exit(99);
    }

    // parent
    close(outPipe[1]);
    close(inPipe[0]);
    fReadFd = outPipe[0];
    fWriteFd = inPipe[1];
    setNonBlocking(fReadFd);

    fPid = pid;
    fRunning = true;
    registerPoll(fReadFd);
    mainLoop->registerWait(pid, this);

    if (fListener)
        fListener->coreConnected();
    return true;
}

void IceAgentCore::stop()
{
    if (!fRunning)
        return;
    fRunning = false;

    if (fWriteFd >= 0)
        close(fWriteFd);
    fWriteFd = -1;

    if (fPid > 0) {
        kill(fPid, SIGTERM);
        // The waiter in the main loop reaps the child; do not waitpid here.
    }
    closeChild();
}

void IceAgentCore::closeChild()
{
    if (fReadFd >= 0) {
        close(fReadFd);
        fReadFd = -1;
    }
    if (fWriteFd >= 0) {
        close(fWriteFd);
        fWriteFd = -1;
    }
    fLines.clear();
}

void IceAgentCore::waitCompleted(int pid, int status)
{
    if (pid != fPid)
        return;
    fRunning = false;
    closeChild();
    int code = 0;
    if (WIFEXITED(status))
        code = WEXITSTATUS(status);
    else if (WIFSIGNALED(status))
        code = -WTERMSIG(status);
    if (fListener)
        fListener->coreDisconnected(code);
}

void IceAgentCore::notifyRead()
{
    if (fReadFd < 0)
        return;
    drainRead();
}

void IceAgentCore::drainRead()
{
    char buf[4096];
    bool eof = false;

    // Drain all currently available bytes into the line buffer. The fd is
    // non-blocking: EAGAIN/EWOULDBLOCK only means nothing more is available
    // right now, so we leave the read loop rather than return early.
    while (true) {
        int rc = ::read(fReadFd, buf, sizeof(buf));
        if (rc > 0) {
            fLines.feed(buf, rc);
            continue;
        }
        if (rc == 0) {
            eof = true;
            break;
        }
        if (errno == EINTR)
            continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            break;
        if (fListener)
            fListener->coreError("IceAgent core read error");
        break;
    }

    // Parse whatever complete lines have accumulated, including any trailing
    // lines delivered before EOF.
    std::string line;
    while (fLines.popLine(line)) {
        IceAgentFrame frame;
        if (!IceAgentParser::parseFrame(line, frame))
            continue;
        switch (frame.kind) {
            case IceAgentFrameResponse: {
                long rid = frame.id.empty() ? -1 : std::stol(frame.id);
                std::string method;
                auto it = fMethodByRequest.find(rid);
                if (it != fMethodByRequest.end()) {
                    method = it->second;
                    fMethodByRequest.erase(it);
                }
                if (fListener)
                    fListener->coreResponse(rid, frame, method);
                break;
            }
            case IceAgentFrameEvent:
                if (fListener)
                    fListener->coreEvent(frame);
                break;
            default:
                break;
        }
    }

    if (eof && fListener)
        fListener->coreError("IceAgent core closed stdout");
}

void IceAgentCore::writeAll(const char* buf, int len)
{
    int off = 0;
    while (off < len) {
        int rc = ::write(fWriteFd, buf + off, len - off);
        if (rc > 0) {
            off += rc;
        } else if (rc == -1 && errno == EINTR) {
            continue;
        } else {
            if (fListener)
                fListener->coreError("IceAgent core write failed");
            return;
        }
    }
}

void IceAgentCore::writeLine(const std::string& line)
{
    if (fWriteFd < 0 || !fRunning)
        return;
    writeAll(line.c_str(), int(line.size()));
    writeAll("\n", 1);
}

long IceAgentCore::sendRequest(const std::string& method)
{
    long id = fNextId++;
    fMethodByRequest[id] = method;
    IceAgentBuilder builder(id, method);
    writeLine(builder.build());
    return id;
}

void IceAgentCore::appInfo()
{
    sendRequest("app.info");
}

void IceAgentCore::listProviders()
{
    sendRequest("providers.list");
}

void IceAgentCore::listSessions()
{
    sendRequest("sessions.list");
}

void IceAgentCore::openSession(const std::string& sessionId)
{
    long id = fNextId++;
    fMethodByRequest[id] = "sessions.open";
    IceAgentBuilder builder(id, "sessions.open");
    builder.paramString("id", sessionId);
    writeLine(builder.build());
}

void IceAgentCore::requestSnapshot(const std::string& sessionId)
{
    long id = fNextId++;
    fMethodByRequest[id] = "session.snapshot";
    IceAgentBuilder builder(id, "session.snapshot");
    builder.paramString("id", sessionId);
    writeLine(builder.build());
}

void IceAgentCore::sendMessage(const std::string& text)
{
    long id = fNextId++;
    fMethodByRequest[id] = "session.send";
    IceAgentBuilder builder(id, "session.send");
    builder.paramString("text", text);
    writeLine(builder.build());
}

void IceAgentCore::listModels()
{
    sendRequest("models.list");
}

void IceAgentCore::selectModel(const std::string& providerId, const std::string& modelId)
{
    long id = fNextId++;
    fMethodByRequest[id] = "session.model";
    IceAgentBuilder builder(id, "session.model");
    builder.paramString("providerId", providerId);
    builder.paramString("modelId", modelId);
    writeLine(builder.build());
}

void IceAgentCore::stopRun()
{
    sendRequest("run.stop");
}

void IceAgentCore::compactContext(const std::string& instructions)
{
    long id = fNextId++;
    fMethodByRequest[id] = "session.compact";
    IceAgentBuilder builder(id, "session.compact");
    builder.paramString("instructions", instructions);
    writeLine(builder.build());
}

void IceAgentCore::respondApproval(const std::string& id, bool allowed)
{
    long rid = fNextId++;
    fMethodByRequest[rid] = "approval.respond";
    IceAgentBuilder builder(rid, "approval.respond");
    builder.paramString("id", id);
    builder.paramBool("allowed", allowed);
    writeLine(builder.build());
}

// vim: set sw=4 ts=4 et:
