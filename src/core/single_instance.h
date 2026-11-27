#pragma once

#include <QLocalServer>
#include <QLockFile>
#include <memory>

class SingleInstance {
public:
    enum class Result { Primary, Activated, Busy, Error };

    Result start();
    QLocalServer& server() { return server_; }

private:
    std::unique_ptr<QLockFile> lock_;
    QLocalServer server_;
};
