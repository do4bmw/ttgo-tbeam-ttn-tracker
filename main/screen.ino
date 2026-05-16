/*

SSD1306 - Screen module (fixed GPS display layout)

Copyright (C) 2018 by Xose Pérez <xose dot perez at gmail dot com>

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.

*/

#include <Wire.h>
#include "SSD1306Wire.h"
#include "OLEDDisplay.h"
#include "images.h"
#include "fonts.h"

#define SCREEN_HEADER_HEIGHT  14
#define LINE_HEIGHT           10
#define STATUS_SHOW_MS      4000   // Statusmeldungen 4s anzeigen

SSD1306Wire *display;

// Letzte Statusmeldung (TTN-Events etc.)
static char  _status_msg[32] = "Waiting GPS...";
static uint32_t _status_time = 0;

// -----------------------------------------------------------------------
// Header-Zeile: #Pakete | GPS-Zeit | Satelliten-Icon
// -----------------------------------------------------------------------
void _screen_header() {
    if (!display) return;

    char buf[22];

    // Links: Paket-Zähler
    snprintf(buf, sizeof(buf), "#%03d", ttn_get_count() % 1000);
    display->setTextAlignment(TEXT_ALIGN_LEFT);
    display->drawString(0, 2, buf);

    // Mitte: GPS-Uhrzeit
    gps_time(buf, sizeof(buf));
    display->setTextAlignment(TEXT_ALIGN_CENTER);
    display->drawString(display->getWidth() / 2, 2, buf);

    // Rechts: Satelliten-Anzahl + Icon
    display->setTextAlignment(TEXT_ALIGN_RIGHT);
    display->drawString(display->getWidth() - SATELLITE_IMAGE_WIDTH - 4, 2,
                        itoa(gps_sats(), buf, 10));
    display->drawXbm(display->getWidth() - SATELLITE_IMAGE_WIDTH, 0,
                     SATELLITE_IMAGE_WIDTH, SATELLITE_IMAGE_HEIGHT, SATELLITE_IMAGE);

    // Trennlinie unter Header
    display->drawLine(0, SCREEN_HEADER_HEIGHT - 1, display->getWidth() - 1,
                      SCREEN_HEADER_HEIGHT - 1);
}

// -----------------------------------------------------------------------
// Öffentliche Funktionen
// -----------------------------------------------------------------------

void screen_show_logo() {
    if (!display) return;
    uint8_t x = (display->getWidth() - TTN_IMAGE_WIDTH) / 2;
    uint8_t y = SCREEN_HEADER_HEIGHT +
                (display->getHeight() - SCREEN_HEADER_HEIGHT - TTN_IMAGE_HEIGHT) / 2 + 1;
    display->drawXbm(x, y, TTN_IMAGE_WIDTH, TTN_IMAGE_HEIGHT, TTN_IMAGE);
}

void screen_off() {
    if (!display) return;
    display->displayOff();
}

void screen_on() {
    if (!display) return;
    display->displayOn();
}

void screen_clear() {
    if (!display) return;
    display->clear();
}

// Positionierter Text (für Boot-Bildschirm)
void screen_print(const char *text, uint8_t x, uint8_t y, uint8_t alignment) {
    DEBUG_MSG(text);
    if (!display) return;
    display->setTextAlignment((OLEDDISPLAY_TEXT_ALIGNMENT) alignment);
    display->drawString(x, y, text);
}

void screen_print(const char *text, uint8_t x, uint8_t y) {
    screen_print(text, x, y, TEXT_ALIGN_LEFT);
}

// Status-Meldung speichern (wird 4s in der untersten Zeile angezeigt)
void screen_print(const char *text) {
    Serial.printf("Screen: %s\n", text);
    strncpy(_status_msg, text, sizeof(_status_msg) - 1);
    _status_msg[sizeof(_status_msg) - 1] = '\0';
    // Zeilenumbruch entfernen
    char *nl = strchr(_status_msg, '\n');
    if (nl) *nl = '\0';
    _status_time = millis();
}

void screen_update() {
    if (display) display->display();
}

void screen_setup() {
    display = new SSD1306Wire(SSD1306_ADDRESS, I2C_SDA, I2C_SCL);
    display->init();
    display->flipScreenVertically();
    display->setFont(Custom_ArialMT_Plain_10);
}

// -----------------------------------------------------------------------
// Haupt-Anzeige: festes GPS-Layout, live aktualisiert
//
//  ┌────────────────────────────┐
//  │ #003   12:34:56      🛰 6  │  <- Header
//  ├────────────────────────────┤
//  │ Lat:  50.293228            │  <- Breitengrad
//  │ Lon:   8.499715            │  <- Längengrad
//  │ Alt:  383m   12.5 km/h     │  <- Höhe + Geschwindigkeit
//  │ HDOP: 1.4    Sats: 6       │  <- Genauigkeit + Sats
//  │ Bat: 3.85V  75%            │  <- Akku (oder Status-Msg)
//  └────────────────────────────┘
// -----------------------------------------------------------------------
void screen_loop() {
    if (!display) return;

    // PMU-Interrupt verarbeiten
    #ifdef T_BEAM_V10
    if (axp192_found && pmu_irq) {
        pmu_irq = false;
        PMU.getIrqStatus();
        if (PMU.isBatChargeStartIrq() || PMU.isVbusInsertIrq()) {
            baChStatus = "Charging";
        }
        if (PMU.isVbusRemoveIrq() || PMU.isBatChargeDoneIrq()) {
            baChStatus = "No Charging";
        }
        Serial.println(baChStatus);
        PMU.clearIrqStatus();
    }
    #endif

    display->clear();
    display->setFont(Custom_ArialMT_Plain_10);
    display->setTextAlignment(TEXT_ALIGN_LEFT);

    _screen_header();

    char buf[32];
    uint8_t y = SCREEN_HEADER_HEIGHT;

    if (!gps_has_fix()) {
        // ---- Kein GPS-Fix: Warte-Anzeige ----
        display->setTextAlignment(TEXT_ALIGN_CENTER);
        uint8_t cx = display->getWidth() / 2;
        display->drawString(cx, y + 4,  "Kein GPS-Signal");
        display->drawString(cx, y + 16, "Sats: " + String(gps_sats()));
        display->drawString(cx, y + 28, _status_msg);
    } else {
        // ---- GPS-Fix vorhanden ----
        display->setTextAlignment(TEXT_ALIGN_LEFT);

        // Zeile 1: Breitengrad
        snprintf(buf, sizeof(buf), "Lat: %10.6f", gps_latitude());
        display->drawString(0, y, buf);
        y += LINE_HEIGHT;

        // Zeile 2: Längengrad
        snprintf(buf, sizeof(buf), "Lon: %10.6f", gps_longitude());
        display->drawString(0, y, buf);
        y += LINE_HEIGHT;

        // Zeile 3: Höhe (links) + Geschwindigkeit (rechts)
        snprintf(buf, sizeof(buf), "Alt:%4dm", (int)gps_altitude());
        display->drawString(0, y, buf);
        snprintf(buf, sizeof(buf), "%5.1fkm/h", gps_speed());
        display->setTextAlignment(TEXT_ALIGN_RIGHT);
        display->drawString(display->getWidth(), y, buf);
        display->setTextAlignment(TEXT_ALIGN_LEFT);
        y += LINE_HEIGHT;

        // Zeile 4: HDOP (links) + Sats (rechts)
        snprintf(buf, sizeof(buf), "HDOP:%.1f", gps_hdop());
        display->drawString(0, y, buf);
        snprintf(buf, sizeof(buf), "Sats:%d", gps_sats());
        display->setTextAlignment(TEXT_ALIGN_RIGHT);
        display->drawString(display->getWidth(), y, buf);
        display->setTextAlignment(TEXT_ALIGN_LEFT);
        y += LINE_HEIGHT;

        // Zeile 5: Status-Msg (4s) → dann Akku-Info
        bool showStatus = (_status_time > 0 && (millis() - _status_time) < STATUS_SHOW_MS);
        if (showStatus) {
            display->drawString(0, y, _status_msg);
        } else if (axp192_found) {
            snprintf(buf, sizeof(buf), "Bat:%.2fV %d%%",
                     PMU.getBattVoltage() / 1000.0,
                     PMU.getBatteryPercent());
            display->drawString(0, y, buf);
        }
    }

    display->display();
}
