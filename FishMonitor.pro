QT += core gui widgets concurrent

CONFIG += c++11
CONFIG += link_pkgconfig

PKGCONFIG += libmodbus

TARGET = FishMonitor
TEMPLATE = app

SOURCES += main.cpp
SOURCES += communication/modbusbus.cpp
SOURCES += sensors/dosensor.cpp
SOURCES += sensors/phsensor.cpp
SOURCES += acquisition/watercollector.cpp
SOURCES += camera/camera.cpp
SOURCES += ui/mainwindow.cpp

HEADERS += communication/modbusbus.h
HEADERS += sensors/dosensor.h
HEADERS += sensors/phsensor.h
HEADERS += data/waterdata.h
HEADERS += acquisition/watercollector.h
HEADERS += camera/camera.h
HEADERS += ui/mainwindow.h

# ONNX Runtime (Raspberry Pi ARM64)
ORT_DIR = $$(HOME)/libs/onnxruntime-linux-aarch64-1.20.1

INCLUDEPATH += $$ORT_DIR/include
LIBS += -L$$ORT_DIR/lib -lonnxruntime
QMAKE_RPATHDIR += $$ORT_DIR/lib

HEADERS += inference/fishdetector.h
SOURCES += inference/fishdetector.cpp

HEADERS += config/systemconfig.h
HEADERS += data/detectionresult.h
HEADERS += control/pumpcontroller.h
HEADERS += hardware/pumpdriver.h

SOURCES += control/pumpcontroller.cpp
SOURCES += hardware/pumpdriver.cpp
