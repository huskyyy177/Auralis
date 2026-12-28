#pragma once
#include "Studio.h"
#include <QQuickWindow>
#include <QGuiApplication>
namespace audio {class Maintenance;class Control;}
void inspectSurfaces(QGuiApplication &,audio::Studio &,audio::Control &,audio::Maintenance &,QQuickWindow *);
int verifyCore(const QString &dir);
int runLab(const QStringList &args);
int measureAccuracy(const QStringList &args);
void inspectUi(QGuiApplication &app,audio::Studio &studio,QQuickWindow *window,const QStringList &args);
