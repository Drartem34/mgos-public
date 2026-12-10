#pragma once
// Інтерфейс сторінок для етапів 1-3: кожна сторінка живе у власному src/pages_*.cpp і реєструється макросом
//
//   static QWidget *buildWifi(MeguminSettings *s) {
//       QVBoxLayout *lay; QScrollArea *page = s->pageBase("wifi", lay);
//       s->hero(lay, "wifi", "Опис…", s->sw("wifi_enabled"));
//       s->section(lay, "Заголовок");
//       lay->addWidget(s->createCard({new SettingRow("Назва", "Опис", s->sw("ключ"))}));
//       return page;
//   }
//   MG_REGISTER_PAGE("wifi", buildWifi);
//
// Сторінка без реєстрації автоматично отримує заглушку «У розробці». CMake підхоплює нові файли сам (GLOB CONFIGURE_DEPENDS).
// Реакція на зміну налаштувань, що вимагає сторінки (sddm_, ui_scale:, sounds_*, fan_mode …): сигнал MeguminSettings::settingChanged.
#include <QMap>
#include <functional>
class QWidget;
class MeguminSettings;

using PageBuilder = std::function<QWidget *(MeguminSettings *)>;
QMap<QString, PageBuilder> &pageRegistry();

struct PageRegistrar {
    PageRegistrar(const QString &id, PageBuilder b) { pageRegistry()[id] = std::move(b); }
};
#define MG_CAT_(a, b) a##b
#define MG_CAT(a, b) MG_CAT_(a, b)
#define MG_REGISTER_PAGE(id, fn) static PageRegistrar MG_CAT(mg_reg_, __LINE__)(id, fn)
