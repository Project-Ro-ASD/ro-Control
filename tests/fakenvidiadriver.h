#pragma once

#include <QSettings>
#include <QTemporaryDir>

// Puts the cards of tests/fakenvml.cpp in place of the real driver for as long
// as it exists. Settings and defaults of a card are described there.
class FakeNvidiaDriver {
public:
  explicit FakeNvidiaDriver(int cards = 1, int fans = 2)
      : m_state(m_directory.filePath(QStringLiteral("cards.ini")),
                QSettings::IniFormat) {
    set("cards", cards);
    for (int card = 0; card < cards; ++card) {
      const QByteArray group = "card" + QByteArray::number(card);
      m_state.setValue(QString::fromLatin1(group + "/uuid"),
                       QString::fromLatin1("GPU-" + group));
      set(group + "/fans", fans);
    }
    qputenv("FAKE_NVML_STATE", m_state.fileName().toUtf8());
    qputenv("RO_CONTROL_NVML_LIBRARY", FAKE_NVML_LIBRARY);
  }
  ~FakeNvidiaDriver() {
    qputenv("RO_CONTROL_NVML_LIBRARY", "/nonexistent");
    qunsetenv("FAKE_NVML_STATE");
  }

  void set(const QByteArray &key, const QVariant &value) {
    m_state.setValue(QString::fromLatin1(key), value);
  }
  int get(const QByteArray &key) const {
    return m_state.value(QString::fromLatin1(key)).toInt();
  }

private:
  QTemporaryDir m_directory;
  QSettings m_state;
};
