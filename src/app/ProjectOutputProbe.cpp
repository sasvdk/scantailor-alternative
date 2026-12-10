#include "ProjectWriter.h"
#include <opencv2/core/utility.hpp>
#include "SelectedPage.h"
// SPDX-License-Identifier: GPL-3.0-or-later
// Read-only project diagnostic: outputs are redirected to the caller's scratch folder.
#include "Application.h"
#include "ProjectReader.h"
#include "ProjectPages.h"
#include "PageSelectionProvider.h"
#include "PageSelectionAccessor.h"
#include "StageSequence.h"
#include "LoadFileTask.h"
#include "ThumbnailPixmapCache.h"
#include "OutputFileNameGenerator.h"
#include "ColorSchemeManager.h"
#include "DarkColorScheme.h"
#include "WorkerThreadPool.h"
#include "FilterUiInterface.h"
#include <QLabel>
#include <QElapsedTimer>
#include "filters/fix_orientation/Task.h"
#include "filters/page_split/Task.h"
#include "filters/deskew/Task.h"
#include "filters/select_content/Task.h"
#include "filters/page_layout/Task.h"
#include "filters/output/Task.h"
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QRunnable>
#include <QThread>
#include <atomic>
#include <iostream>
#include <mutex>
#ifdef Q_OS_WIN
#include <windows.h>
#include <crtdbg.h>
#endif
class ProbePages : public PageSelectionProvider {
 public:
  PageSequence pages;
  PageSequence allPages()const override{return pages;}
  std::set<PageId> selectedPages()const override{return {};}
  std::vector<PageRange> selectedRanges()const override{return {};}
};
int main(int argc,char** argv){
#ifdef Q_OS_WIN
  SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
  _set_abort_behavior(0,_WRITE_ABORT_MSG|_CALL_REPORTFAULT);
#endif
  std::set_terminate([]{try{if(auto e=std::current_exception())std::rethrow_exception(e);}catch(const std::exception& e){std::cerr<<"TERMINATE: "<<e.what()<<std::endl;}std::_Exit(91);});
  Application app(argc,argv);QTemporaryDir config;
  // Measurement switch: OpenCV threads per process (cv::setNumThreads); unset = OpenCV default.
  if(qEnvironmentVariableIsSet("STA_CV_THREADS"))cv::setNumThreads(qEnvironmentVariableIntValue("STA_CV_THREADS"));
  QCoreApplication::setOrganizationName("STA-Test");QCoreApplication::setApplicationName("project-output-probe");
  QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,config.path());
  ColorSchemeManager::instance().setColorScheme(DarkColorScheme());
  if(argc==2 && QString::fromLocal8Bit(argv[1])=="--worker-error-check") {
    class ThrowTask : public BackgroundTask {
     public:
      explicit ThrowTask(bool logic):BackgroundTask(BATCH),m_logic(logic){}
      FilterResultPtr operator()() override {
        if(m_logic)throw std::invalid_argument("test geometry error");
        throw std::runtime_error("test processing error");
      }
     private:bool m_logic;
    };
    class Ui : public FilterUiInterface {
     public:
      std::unique_ptr<QWidget> image;
      void setOptionsWidget(FilterOptionsWidget*,Ownership) override{}
      void setImageWidget(QWidget* w,Ownership,DebugImages*,bool) override{image.reset(w);}
      void invalidateThumbnail(const PageId&) override{}
      void invalidateAllThumbnails() override{}
      std::shared_ptr<AbstractCommand<void>> relinkingDialogRequester()override{return {};}
    };
    for(bool logic:{false,true}) {
      WorkerThreadPool workers;FilterResultPtr delivered;
      QObject::connect(&workers,&WorkerThreadPool::taskResult,&app,[&](const BackgroundTaskPtr&,const FilterResultPtr& result){delivered=result;});
      workers.submitTask(std::make_shared<ThrowTask>(logic));QElapsedTimer timer;timer.start();
      while(!delivered&&timer.elapsed()<3000){QApplication::processEvents();QThread::msleep(2);}
      workers.shutdown();if(!delivered||delivered->filter())return 10;
      Ui ui;delivered->updateUI(&ui);bool found=false;
      for(auto* label:ui.image->findChildren<QLabel*>())if(label->text().contains(logic?"test geometry error":"test processing error"))found=true;
      if(!found)return 11;
    }
    std::cout<<"Worker runtime/geometry exceptions delivered as readable error panels; process remains alive"<<std::endl;
    return 0;
  }
  if(argc<3)return 2;
  QFile input(QString::fromLocal8Bit(argv[1]));if(!input.open(QIODevice::ReadOnly))return 3;
  QDomDocument doc;if(!doc.setContent(&input))return 4;
  const QString scratch=QFileInfo(QString::fromLocal8Bit(argv[2])).absoluteFilePath();
  if(QFileInfo(input.fileName()).absolutePath()==scratch)return 5;
  QDir().mkpath(scratch);doc.documentElement().setAttribute("outputDirectory",scratch);
  ProjectReader reader(doc,input.fileName());if(!reader.success())return 6;
  auto provider=std::make_shared<ProbePages>();provider->pages=reader.pages()->toPageSequence(PAGE_VIEW);
  StageSequence stages(reader.pages(),PageSelectionAccessor(provider));reader.readFilterSettings(stages.filters());
  auto thumbs=std::make_shared<ThumbnailPixmapCache>(scratch+"/thumbs",QSize(200,200),50,50);
  OutputFileNameGenerator names(reader.namingDisambiguator(),scratch,Qt::LeftToRight);
  const int workers=argc>3?atoi(argv[3]):1,first=argc>4?atoi(argv[4]):0,last=argc>5?atoi(argv[5]):int(provider->pages.numPages());
  const bool contentOnly = qEnvironmentVariableIsSet("STA_PROBE_CONTENT_ONLY");
  QThreadPool pool;pool.setMaxThreadCount(workers);std::atomic<int> done{0},failed{0};std::mutex log;
  for(int n=first;n<last&&n<int(provider->pages.numPages());++n){
    auto page=provider->pages.pageAt(size_t(n));
    auto output=contentOnly ? nullptr : stages.outputFilter()->createTask(page.id(),thumbs,names,true,false);
    auto layout=contentOnly ? nullptr : stages.pageLayoutFilter()->createTask(page.id(),output,true,false);
    auto content=stages.selectContentFilter()->createTask(page.id(),layout,true,false);
    auto deskew=stages.deskewFilter()->createTask(page.id(),content,true,false);
    auto split=stages.pageSplitFilter()->createTask(page,deskew,true,false);
    auto orientation=stages.fixOrientationFilter()->createTask(page.id(),split,true);
    auto task=std::make_shared<LoadFileTask>(BackgroundTask::BATCH,page,thumbs,reader.pages(),orientation);
    pool.start(QRunnable::create([&,task,page,n]{
      {std::lock_guard<std::mutex> lock(log);std::cout<<"START "<<n<<" "<<QFileInfo(page.imageId().filePath()).fileName().toStdString()<<std::endl;}
      try{
        auto result=(*task)();
        if (contentOnly) {
          if (!result || result->filter() != stages.selectContentFilter()) {
            throw std::runtime_error("No successful Select Content result");
          }
        } else if(!result||result->filter()!=stages.outputFilter()||!QFileInfo::exists(names.filePathFor(page.id())))throw std::runtime_error("No successful Output result");
        int complete=++done;std::lock_guard<std::mutex> lock(log);std::cout<<"DONE "<<n<<" total="<<complete<<std::endl;
      }catch(const std::exception& e){++failed;std::lock_guard<std::mutex> lock(log);std::cerr<<"ERROR "<<n<<" "<<e.what()<<std::endl;}
    }));
  }
  while(!pool.waitForDone(20))QApplication::processEvents();
  QApplication::processEvents();std::cout<<"FINISHED success="<<done<<" failed="<<failed<<std::endl;
  if(!failed && qEnvironmentVariableIsSet("STA_PROBE_SAVE_STATE")){ProjectWriter writer(reader.pages(),SelectedPage(),names);if(!writer.write(scratch+"/benchmark-state.ScanTailor",stages.filters()))return 7;}
  return failed?1:0;
}
