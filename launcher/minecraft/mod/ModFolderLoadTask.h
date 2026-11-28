#pragma once
#include <QDir>
#include <QMap>
#include <QObject>
#include <QRunnable>
#include <memory>

#include "Mod.h"

class ModFolderLoadTask : public QObject, public QRunnable
{
  Q_OBJECT
public:
  struct Result
  {
    QMap<QString, Mod> mods;
  };
  using ResultPtr = std::shared_ptr<Result>;
  ResultPtr
  result () const
  {
    return m_result;
  }

public:
  ModFolderLoadTask (QDir dir);
  void run ();
signals:
  void succeeded ();

private:
  QDir m_dir;
  ResultPtr m_result;
};
