// ShadedPathV.cpp : This file contains the 'main' function. Program execution begins and ends there.

#include "mainheader.h"
#include "AppSupport.h"
#include "SimpleMultiApp.h"
#include "SimpleMultiWin.h"
#include "LineApp.h"
#include "SimpleApp.h"
#include "DeviceCoordApp.h"
#include "GeneratedTexturesApp.h"
#include "gltfTerrainApp.h"
#include "gltfObjectsApp.h"
#include "glbLodMerger.h"
#include "BillboardDemo.h"
#include "TextureViewer.h"
#include "LandscapeDemo1.h"
#include "incoming.h"
#include "LandscapeGenerator.h"
#include "Loader.h"
#include "MeshManager.h"
#include "Rocks.h"
#include "Forest.h"
#include "SceneEditor.h"
#include "LODEditor.h"

int mainOne(int argc, char* argv[]);
int mainTwo(int argc, char* argv[]);

int main(int argc, char* argv[])
{
    mainOne(argc, argv);
    //mainTwo(argc, argv);
}

int mainOne(int argc, char* argv[])
{
    //mainSimpleMultiWin(); return 0; // use with care, see notes in SimpleMultiWin.h
    //mainSimpleMultiApp(); return 0;

    //LineApp app; // vr ok
    //SimpleApp app; // vr ok (some stuttering - will not be investigated)
    //DeviceCoordApp app; // vr not supported
    //gltfTerrainApp app; // vr ok
    //GeneratedTexturesApp app; // TODO: does not even work in 2D
    //gltfObjectsApp app; // vr ok, also skybox
    //BillboardDemo app; // vr ok
    //TextureViewer app; // vr ok
    //LandscapeDemo app; // vr ok
    //Incoming app;
    //LandscapeGenerator app; // vr ok with limited support
    //Loader app;
    //MeshManager app;
    //Rocks app;
    //Forest app;
    //glbLodMerger app; // vr not supported
    //LODEditor app;
    SceneEditor app;

    Log("main() start!\n");
    if (app.isCLITool) {
        ContinuationInfo cont;
        cont.argc = argc;
        cont.argv = argv;
        app.run(&cont);
        return 1;
    }
    ShadedPathEngine engine;
    engine
        .setEnableLines(true)
        .setDebugWindowPosition(true)
        .setEnableUI(true)
        //.setEnableSound(true)
        //.setVR(true)
        //.setStereo(true)
        .failIfNoVR(true)
        //.setSingleThreadMode(true)
        //.enableStereoPresentation()
        .overrideCPUCores(4)
        .configureParallelAppDrawCalls(2)
        .setMaxTextures(50)
        .setMaxMeshes(1000)
        .setMaxCollections(100)
        .setMeshStorageSizeGB(1.29999f) //        .setMeshStorageSizeGB(3.9999f)
        //.setMeshStorageSizeGB(4.0f)
        //.setFixedPhysicalDeviceIndex(1) // if GPU card is available it should be device 0. device 1 is usually the integrated Intel/AMD GPU
        //.enableGlobalWireframe()
        .enableMeshShader()
        .setMaxObjects(301000)
        .setMaxMovingObjects(500)
        ;

    engine.initGlobal();
    ContinuationInfo cont;
    engine.registerApp((ShadedPathApplication*)&app);
    engine.app->run(&cont);
    return 1;
}

void runEngine(ShadedPathApplication* app) {
    ShadedPathEngine engine;
    engine
        .setEnableLines(true)
        .setDebugWindowPosition(true)
        .setEnableUI(true)
        .setEnableSound(true)
        .setVR(false)
        .failIfNoVR(true)
        .overrideCPUCores(4)
        .configureParallelAppDrawCalls(2)
        .setMaxTextures(50);

    engine.initGlobal();
    ContinuationInfo cont;
    engine.registerApp(app);
    engine.app->run(&cont);
}

void runLoader(Loader * ptr) {
    //Loader app;
    runEngine((ShadedPathApplication*)ptr);
}

int mainTwo(int argc, char* argv[])
{
    Loader app1;
    Loader app2;

    std::thread engineThread1(runLoader, &app1);
    std::thread engineThread2(runEngine, (ShadedPathApplication*)&app2);

    engineThread1.join();
    engineThread2.join();

    return 0;
}
