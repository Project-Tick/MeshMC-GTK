#pragma once

#include <QFuture>
#include <QFutureWatcher>
#include <QUrl>

#include "BaseInstance.h"
#include "BaseVersion.h"
#include "InstanceTask.h"
#include "net/NetJob.h"
#include "settings/SettingsObject.h"

class LegacyUpgradeTask : public InstanceTask
{
  Q_OBJECT
public:
  explicit LegacyUpgradeTask (InstancePtr origInstance);

protected:
  //! Entry point for tasks.
  virtual void executeTask () override;
  void copyFinished ();
  void copyAborted ();

private: /* data */
  InstancePtr m_origInstance;
  QFuture<bool> m_copyFuture;
  QFutureWatcher<bool> m_copyFutureWatcher;
};
