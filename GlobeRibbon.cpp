#include "pch.h"
#include <afxribbonbar.h>
#include "GlobeRibbon.h"
#include "GlobeCommands.h"
#include <vector>
#include <utility>
void CreateGlobeRibbon(CMFCRibbonBar& ribbon)
{
    auto map=ribbon.AddCategory(L"지도",0,0);
    auto sources=map->AddPanel(L"지도 소스");
    sources->Add(new CMFCRibbonButton(ID_G3_LOCAL,L"원본 지도"));
    sources->Add(new CMFCRibbonButton(ID_G3_TILES,L"타일 지도"));
    sources->Add(new CMFCRibbonButton(ID_G3_NETWORK,L"네트워크 지도"));
    sources->Add(new CMFCRibbonButton(ID_G3_RELOAD,L"설정 다시 읽기"));
    auto move=map->AddPanel(L"화면");
    move->Add(new CMFCRibbonButton(ID_G3_ZOOM_IN,L"확대"));
    move->Add(new CMFCRibbonButton(ID_G3_ZOOM_OUT,L"축소"));
    move->Add(new CMFCRibbonButton(ID_G3_HOME,L"전체 지구"));
    move->Add(new CMFCRibbonCheckBox(ID_G3_AUTOSCALE,L"자동 축척"));
    auto search=map->AddPanel(L"검색 / 속성");
    search->Add(new CMFCRibbonButton(ID_G3_IDENTIFY,L"클릭 속성조회"));
    search->Add(new CMFCRibbonEdit(ID_G3_SEARCH_TEXT,140,L"검색어"));
    search->Add(new CMFCRibbonButton(ID_G3_SEARCH,L"현재 범위 검색"));
    auto terrain=ribbon.AddCategory(L"지형",0,0);
    auto source=terrain->AddPanel(L"고도 데이터");
    source->Add(new CMFCRibbonButton(ID_G3_DTED,L"DTED / GeoTIFF"));
    source->Add(new CMFCRibbonButton(ID_G3_TERRAIN_LOCAL,L"로컬 terrain"));
    source->Add(new CMFCRibbonButton(ID_G3_TERRAIN_SERVER,L"terrain 서버"));
    source->Add(new CMFCRibbonCheckBox(ID_G3_TERRAIN_SHOW,L"지형 표시"));
    auto height=terrain->AddPanel(L"고도 배율");
    height->Add(new CMFCRibbonButton(ID_G3_HEIGHT_1,L"실제 높이 (1배)"));
    height->Add(new CMFCRibbonButton(ID_G3_HEIGHT_2,L"2배"));
    height->Add(new CMFCRibbonButton(ID_G3_HEIGHT_5,L"5배"));
    auto view=ribbon.AddCategory(L"보기",0,0);
    auto panels=view->AddPanel(L"지도와 객체");
    panels->Add(new CMFCRibbonButton(ID_G3_LAYERS,L"지도레이어 관리"));
    panels->Add(new CMFCRibbonCheckBox(ID_G3_GRID,L"경위도 격자"));
    panels->Add(new CMFCRibbonCheckBox(ID_G3_MODELS,L"3D 모델 표시"));
    panels->Add(new CMFCRibbonButton(ID_G3_MODEL_FOCUS,L"모델 위치로 이동"));
    auto overlay=ribbon.AddCategory(L"투명도",0,0);
    auto draw=overlay->AddPanel(L"도형 그리기");
    for(const auto& item:std::vector<std::pair<UINT,const wchar_t*>>{{ID_G3_PAN,L"지도 이동"},{ID_G3_SELECT,L"객체 선택"},
        {ID_G3_LINE,L"선"},{ID_G3_RECTANGLE,L"사각형"},{ID_G3_ELLIPSE,L"타원"},{ID_G3_POLYLINE,L"폴리라인"},
        {ID_G3_POLYGON,L"폴리곤"},{ID_G3_TEXT,L"글상자"},{ID_G3_SYMBOL,L"군대부호"}})
        draw->Add(new CMFCRibbonButton(item.first,item.second));
    auto edit=overlay->AddPanel(L"편집");
    for(const auto& item:std::vector<std::pair<UINT,const wchar_t*>>{{ID_G3_UNDO,L"Undo"},{ID_G3_REDO,L"Redo"},
        {ID_G3_SYMBOL_EDIT,L"군대부호 속성"},{ID_G3_COPY,L"복사"},{ID_G3_CUT,L"잘라내기"},{ID_G3_PASTE,L"붙여넣기"},{ID_G3_DELETE,L"삭제"},
        {ID_G3_GROUP,L"그룹"},{ID_G3_UNGROUP,L"그룹 해제"},{ID_G3_SAVE,L"저장"},{ID_G3_OPEN,L"불러오기"}})
        edit->Add(new CMFCRibbonButton(item.first,item.second));
    auto symbolSize=new CMFCRibbonEdit(ID_G3_SYMBOL_SIZE,60,L"부호 크기(mm)");symbolSize->SetEditText(L"7");edit->Add(symbolSize);
    auto text=overlay->AddPanel(L"글꼴");
    auto contents=new CMFCRibbonEdit(ID_G3_TEXT_VALUE,160,L"내용");text->Add(contents);
    auto font=new CMFCRibbonEdit(ID_G3_FONT_VALUE,100,L"글꼴");font->SetEditText(L"맑은 고딕");text->Add(font);
    auto size=new CMFCRibbonEdit(ID_G3_SIZE_VALUE,50,L"크기");size->SetEditText(L"14");text->Add(size);
    auto analysis=ribbon.AddCategory(L"분석",0,0)->AddPanel(L"측정과 지형 분석");
    for(const auto& item:std::vector<std::pair<UINT,const wchar_t*>>{{ID_G3_DISTANCE,L"거리 측정"},{ID_G3_AREA,L"면적 측정"},
        {ID_G3_PROFILE,L"지형 단면도"},{ID_G3_VIEWSHED,L"가시권"},{ID_G3_BEARING,L"반경 / 베어링"},{ID_G3_ANALYSIS_FINISH,L"측정 완료(Enter)"},{ID_G3_ANALYSIS_CANCEL,L"입력 취소(Esc)"},{ID_G3_CLEAR_ANALYSIS,L"분석 결과 초기화"}})
        analysis->Add(new CMFCRibbonButton(item.first,item.second));
    auto range=new CMFCRibbonEdit(ID_G3_ANALYSIS_RANGE,80,L"범위(m)");range->SetEditText(L"1000");analysis->Add(range);
    auto observer=new CMFCRibbonEdit(ID_G3_OBSERVER_HEIGHT,80,L"관측 높이(m)");observer->SetEditText(L"20");analysis->Add(observer);
    auto sync=ribbon.AddCategory(L"동기화",0,0)->AddPanel(L"C4IMap");
    sync->Add(new CMFCRibbonButton(ID_G3_SYNC_START,L"동기화 시작"));
    sync->Add(new CMFCRibbonButton(ID_G3_SYNC_STOP,L"중단 / 단독 실행"));
}
