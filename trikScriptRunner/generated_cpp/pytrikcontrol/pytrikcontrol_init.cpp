#include <PythonQt.h>
#include <PythonQtConversion.h>
#include "pytrikcontrol0.h"



void PythonQt_init_PyTrikControl(PyObject* module) {
PythonQt::priv()->registerCPPClass("trikControl", "", "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl>, nullptr, module, 0);
PythonQt::priv()->registerClass(&trikControl::BatteryInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__BatteryInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::BatteryInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::BatteryInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::BrickInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__BrickInterface>, nullptr, module, 0);
PythonQt::priv()->registerCPPClass("trikControl::CameraDeviceInterface", "", "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__CameraDeviceInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::CameraDeviceInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::CameraDeviceInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::ClassifierSensorInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__ClassifierSensorInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::ClassifierSensorInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::ClassifierSensorInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::ColorSensorInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__ColorSensorInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::ColorSensorInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::ColorSensorInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::DetectionSensorInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__DetectionSensorInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::DetectionSensorInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::DetectionSensorInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerCPPClass("trikControl::DeviceInterface", "", "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__DeviceInterface>, nullptr, module, 0);
PythonQt::priv()->registerClass(&trikControl::DisplayInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__DisplayInterface>, nullptr, module, 0);
PythonQt::priv()->registerClass(&trikControl::EncoderInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__EncoderInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::EncoderInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::EncoderInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::EventCodeInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__EventCodeInterface>, nullptr, module, 0);
PythonQt::priv()->registerClass(&trikControl::EventDeviceInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__EventDeviceInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::EventDeviceInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::EventDeviceInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::EventInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__EventInterface>, nullptr, module, 0);
PythonQt::priv()->registerClass(&trikControl::FifoInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__FifoInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::FifoInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::FifoInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::GamepadInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__GamepadInterface>, nullptr, module, 0);
PythonQt::priv()->registerClass(&trikControl::GyroSensorInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__GyroSensorInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::GyroSensorInterface", "trikControl::VectorSensorInterface",PythonQtUpcastingOffset<trikControl::GyroSensorInterface,trikControl::VectorSensorInterface>());
PythonQt::self()->addParentClass("trikControl::GyroSensorInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::GyroSensorInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::I2cDeviceInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__I2cDeviceInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::I2cDeviceInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::I2cDeviceInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::IrCameraInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__IrCameraInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::IrCameraInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::IrCameraInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::KeysInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__KeysInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::KeysInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::KeysInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::LedInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__LedInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::LedInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::LedInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::LidarInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__LidarInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::LidarInterface", "trikControl::VectorSensorInterface",PythonQtUpcastingOffset<trikControl::LidarInterface,trikControl::VectorSensorInterface>());
PythonQt::self()->addParentClass("trikControl::LidarInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::LidarInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::LineSensorInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__LineSensorInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::LineSensorInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::LineSensorInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::MarkerInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__MarkerInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::MarkerInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::MarkerInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::MotorInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__MotorInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::MotorInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::MotorInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::ObjectSensorInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__ObjectSensorInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::ObjectSensorInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::ObjectSensorInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::PwmCaptureInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__PwmCaptureInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::PwmCaptureInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::PwmCaptureInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::SensorInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__SensorInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::SensorInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::SensorInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::SoundSensorInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__SoundSensorInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::SoundSensorInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::SoundSensorInterface,trikControl::DeviceInterface>());
PythonQt::priv()->registerClass(&trikControl::VectorSensorInterface::staticMetaObject, "PyTrikControl", PythonQtCreateObject<PythonQtWrapper_trikControl__VectorSensorInterface>, nullptr, module, 0);
PythonQt::self()->addParentClass("trikControl::VectorSensorInterface", "trikControl::DeviceInterface",PythonQtUpcastingOffset<trikControl::VectorSensorInterface,trikControl::DeviceInterface>());


}
