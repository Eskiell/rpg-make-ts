#pragma once
#include <QCommandLineParser>
#include <QCoreApplication>
#include <memory>

namespace rpg {
std::unique_ptr<QCoreApplication> gameApplication(int &argc, char **argv, QCommandLineParser &parser);
int launchGame(const QCommandLineParser &parser, const QString &path, bool packaged);
} // namespace rpg
