#pragma once

#include <QList>
#include <QString>
#include <cstddef>

#include "net/Mode.h"

class PackProfile;

struct RemoteLoadStatus
{
  enum class Type
  {
    Index,
    List,
    Version
  } type = Type::Version;
  gsize PackProfileIndex = 0;
  bool finished = false;
  bool succeeded = false;
  QString error;
};

struct ComponentUpdateTaskData
{
  PackProfile *m_list = nullptr;
  QList<RemoteLoadStatus> remoteLoadStatusList;
  bool remoteLoadSuccessful = true;
  gsize remoteTasksInProgress = 0;
  ComponentUpdateTask::Mode mode;
  Net::Mode netmode;
};
