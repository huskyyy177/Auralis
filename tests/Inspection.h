#pragma once
#include "Studio.h"
#include <QQuickWindow>
#include <QGuiApplication>
int verifyCore(const QString &dir);
int measureAccuracy(const QStringList &args);
void inspectUi(QGuiApplication &app,audio::Studio &studio,QQuickWindow *window,const QStringList &args);
