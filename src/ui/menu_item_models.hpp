// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/catalogs/crafting_catalog.hpp"
#include <cstring>

namespace ubc::menu_design {
// Asset references and inventory orientations for the crafting catalog.
// The preview loads each mesh from the active game resource system.
struct Model {
  const char* instance;
  const char* mesh;
  int category, flags, distance, pitch, yaw, roll;
};
inline constexpr Model models[]{
    {"ITAT_ADDON_KEILERFUR", "ITAT_WARGFUR.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITAT_DRAGONBLOOD", "ITAT_DRAGONBLOOD.3DS", 1, 0, 200, 0, 0, 0},
    {"ITAT_DRAGONEGG_MIS", "ITAT_DRAGONEGG_NEW.3DS", 1, 0, 0, 0, 0, 0},
    {"ITAT_LURKERSKIN", "ITAT_LURKERSKIN.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITAT_SHADOWFUR", "ITAT_SHADOWFUR.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITAT_SHARKSKIN", "ITAT_SHARKSKIN.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITAT_SHARKTEETH", "ITAT_SHARKTEETH.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITAT_SHEEPFUR", "ITAT_SHEEPFUR.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITAT_STING", "ITAT_STING.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITAT_TROLLBLACKFUR", "ITAT_TROLLFUR.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITAT_TROLLFUR", "ITAT_TROLLFUR.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITAT_WARGFUR", "ITAT_WARGFUR.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITAT_WOLFFUR", "ITAT_WOLFFUR.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITFOMUTTON", "ITFOMUTTON.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITFOMUTTONRAW", "ITFOMUTTONRAW.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITFO_ADDON_LOUSHAMMER", "ITMI_RUM_01.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITFO_ADDON_PFEFFER_01", "ITMI_POCKET.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITFO_ADDON_RUM", "ITMI_RUM_02.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITFO_ADDON_SCHLAFHAMMER", "ITMI_RUM_01.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITFO_ADDON_SCHNELLERHERING", "ITMI_RUM_01.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITFO_FISH", "ITFO_FISH.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITFO_HONEY", "ITFO_HONEY.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITFO_MOLERATMUTTONRAW", "ITFOMUTTONRAW.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITFO_NICLAS", "ITFOMUTTON.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITFO_PILZBRATEN", "ITFO_STEW_MUSHROOM_02.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITFO_WATER", "ITFO_WATER.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITFO_WINE", "ITFO_WINE.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITMISWORDBLADE", "ITMISWORDBLADE.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITMISWORDBLADEHOT", "ITMISWORDBLADEHOT.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITMISWORDRAW", "ITMISWORDRAW.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITMISWORDRAWHOT", "ITMISWORDRAWHOT.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITMI_ADDON_JOINT_01", "ITMI_JOINT_US.3DS", 1, 2097152, 400, 0, 0, 0},
    {"ITMI_APFELTABAK", "ITMI_POCKET.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITMI_DARKPEARL", "ITMI_DARKPEARL.3DS", 1, 2097152, 200, 0, 0, 0},
    {"ITMI_FLASK", "ITMI_FLASK.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITMI_HONIGTABAK", "ITMI_POCKET.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITMI_JOINT", "ITMI_JOINT_US.3DS", 1, 2097152, 400, 0, 0, 0},
    {"ITMI_LEATHER", "ITMI_LEATHER_01.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITMI_LWORK_01", "ITMI_LWORK_01.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITMI_NUGGET", "ITMI_NUGGET.3DS", 1, 2097152, 250, 0, 0, 0},
    {"ITMI_PAN", "ITMI_PAN.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITMI_PANFULL", "ITMI_PANFULL.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITMI_PILZTABAK", "ITMI_POCKET.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITMI_PITCH", "ITMI_PITCH.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITMI_PLIERS_SMLT", "ITMI_PLIERS_SMLT.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITMI_PLIERS_SMLT_2", "ITMI_PLIERS_SMLT_2.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITMI_ROCKCRYSTAL", "ITMI_ROCKCRYSTAL.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITMI_SAW", "ITMI_SAW.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITMI_SULFUR", "ITMI_SULFUR.3DS", 1, 2097152, 250, 0, 0, 0},
    {"ITMI_SUMPFTABAK", "ITMI_POCKET.3DS", 1, 2097152, 0, 0, 0, 0},
    {"ITMI_WOODBAR_BIG", "ITMI_WOODBAR_02.3DS", 1, 2097152, 105, 40, 0, 145},
    {"ITMW_1H_BLESSED_01", "ITMW_030_1H_PAL_SWORD_BASTARD_RAW_01.3DS", 2, 0, 0, 0, 0, 0},
    {"ITMW_1H_BLESSED_01_SHARPED", "ITMW_030_1H_PAL_SWORD_BASTARD_RAW_01.3DS", 2, 0, 0, 0, 0, 0},
    {"ITMW_1H_BLESSED_02", "ITMW_030_1H_PAL_SWORD_BASTARD_RAW_01.3DS", 2, 0, 0, 0, 0, 0},
    {"ITMW_1H_BLESSED_02_SHARPED", "ITMW_030_1H_PAL_SWORD_BASTARD_RAW_01.3DS", 2, 0, 0, 0, 0, 0},
    {"ITMW_1H_BLESSED_03", "ITMW_030_1H_PAL_SWORD_BASTARD_RAW_01.3DS", 2, 0, 0, 0, 0, 0},
    {"ITMW_1H_BLESSED_03_SHARPED", "ITMW_030_1H_PAL_SWORD_BASTARD_RAW_01.3DS", 2, 0, 0, 0, 0, 0},
    {"ITMW_1H_COMMON_01", "ITMW_030_1H_COMMON_SWORD_01.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_1H_MACE_L_04", "ITMW_010_1H_SLEDGEHAMMER_01.3DS", 2, 32768, 0, 0, 0, 0},
    {"ITMW_1H_PAL_SWORD", "ITMW_030_1H_PAL_SWORD_02.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_1H_PAL_SWORD_SHARPED", "ITMW_030_1H_PAL_SWORD_02.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_1H_SLD_SWORD", "ITMW_025_1H_SLD_SWORD_01.3DS", 2, 32768, 0, 0, 0, 0},
    {"ITMW_1H_SLD_SWORD_SHARPED", "ITMW_025_1H_SLD_SWORD_01.3DS", 2, 32768, 0, 0, 0, 0},
    {"ITMW_1H_SPECIAL_01", "ITMW_045_1H_SWORD_SMITH_02.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_1H_SPECIAL_01_SHARPED", "ITMW_045_1H_SWORD_SMITH_02.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_1H_SPECIAL_02", "ITMW_060_1H_SWORD_SMITH_03.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_1H_SPECIAL_02_SHARPED", "ITMW_060_1H_SWORD_SMITH_03.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_1H_SPECIAL_03", "ITMW_075_1H_SWORD_SMITH_04.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_1H_SPECIAL_03_SHARPED", "ITMW_075_1H_SWORD_SMITH_04.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_1H_SPECIAL_04", "ITMW_090_1H_SWORD_SMITH_05.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_1H_SPECIAL_04_SHARPED", "ITMW_090_1H_SWORD_SMITH_05.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_2H_BLESSED_01", "ITMW_040_2H_PAL_SWORD_HEAVY_RAW_01.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_2H_BLESSED_01_SHARPED", "ITMW_040_2H_PAL_SWORD_HEAVY_RAW_01.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_2H_BLESSED_02", "ITMW_040_2H_PAL_SWORD_HEAVY_RAW_01.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_2H_BLESSED_02_SHARPED", "ITMW_040_2H_PAL_SWORD_HEAVY_RAW_01.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_2H_BLESSED_03", "ITMW_040_2H_PAL_SWORD_HEAVY_RAW_01.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_2H_BLESSED_03_SHARPED", "ITMW_040_2H_PAL_SWORD_HEAVY_RAW_01.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_2H_PAL_SWORD", "ITMW_040_2H_PAL_SWORD_03.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_2H_PAL_SWORD_SHARPED", "ITMW_040_2H_PAL_SWORD_03.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_2H_SLD_SWORD", "ITMW_035_2H_SLD_SWORD_01.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_2H_SLD_SWORD_SHARPED", "ITMW_035_2H_SLD_SWORD_01.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_2H_SPECIAL_01", "ITMW_050_2H_SWORD_SMITH_02.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_2H_SPECIAL_01_SHARPED", "ITMW_050_2H_SWORD_SMITH_02.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_2H_SPECIAL_02", "ITMW_070_2H_SWORD_SMITH_03.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_2H_SPECIAL_02_SHARPED", "ITMW_070_2H_SWORD_SMITH_03.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_2H_SPECIAL_03", "ITMW_090_2H_SWORD_SMITH_04.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_2H_SPECIAL_03_SHARPED", "ITMW_090_2H_SWORD_SMITH_04.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_2H_SPECIAL_04", "ITMW_110_2H_SWORD_SMITH_05.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_2H_SPECIAL_04_SHARPED", "ITMW_110_2H_SWORD_SMITH_05.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_ELBASTARDO", "ITMW_065_1H_SWORD_BASTARD_03.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_RUBINKLINGE", "ITMW_050_1H_SWORD_05.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_RUBINKLINGE_SHARPED", "ITMW_050_1H_SWORD_05.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_SCHWERT1", "ITMW_035_1H_SWORD_04.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_SCHWERT1_SHARPED", "ITMW_035_1H_SWORD_04.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_SCHWERT3", "ITMW_045_1H_SWORD_BASTARD_01.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_SCHWERT3_SHARPED", "ITMW_045_1H_SWORD_BASTARD_01.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_SCHWERT4", "ITMW_045_1H_SWORD_LONG_04.3DS", 2, 16384, 0, 0, 0, 0},
    {"ITMW_ZWEIHAENDER2", "ITMW_055_2H_SWORD_LIGHT_05.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITMW_ZWEIHAENDER2_SHARPED", "ITMW_055_2H_SWORD_LIGHT_05.3DS", 2, 65536, 0, 0, 0, 0},
    {"ITPL_BEET", "ITPL_BEET.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITPL_DEX_HERB_01", "ITPL_DEX_HERB_01.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITPL_HEALTH_HERB_01", "ITPL_HEALTH_HERB_01.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITPL_HEALTH_HERB_02", "ITPL_HEALTH_HERB_02.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITPL_HEALTH_HERB_03", "ITPL_HEALTH_HERB_03.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITPL_MANA_HERB_01", "ITPL_MANA_HERB_01.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITPL_MANA_HERB_02", "ITPL_MANA_HERB_02.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITPL_MANA_HERB_03", "ITPL_MANA_HERB_03.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITPL_MUSHROOM_01", "ITPL_MUSHROOM_01.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITPL_PERM_HERB", "ITPL_PERM_HERB.3DS", 32, 0, 0, 0, 0, 0},
    {"ITPL_SPEED_HERB_01", "ITPL_SPEED_HERB_01.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITPL_STRENGTH_HERB_01", "ITPL_STRENGTH_HERB_01.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITPL_SWAMPHERB", "ITPL_SWAMPHERB.3DS", 32, 2097152, 0, 0, 0, 0},
    {"ITPL_TEMP_HERB", "ITPL_TEMP_HERB.3DS", 32, 0, 0, 0, 0, 0},
    {"ITPO_ADDON_GEIST_01", "ITPO_PERM_STR.3DS", 128, 2097152, 0, 0, 0, 0},
    {"ITPO_ADDON_GEIST_02", "ITPO_PERM_STR.3DS", 128, 2097152, 0, 0, 0, 0},
    {"ITPO_HEALTH_01", "ITPO_HEALTH_01.3DS", 128, 2097152, 0, 0, 0, 0},
    {"ITPO_HEALTH_02", "ITPO_HEALTH_02.3DS", 128, 2097152, 0, 0, 0, 0},
    {"ITPO_HEALTH_03", "ITPO_HEALTH_03.3DS", 128, 2097152, 0, 0, 0, 0},
    {"ITPO_HEALTH_ADDON_04", "ITPO_HEALTH_03.3DS", 128, 2097152, 0, 0, 0, 0},
    {"ITPO_MANA_01", "ITPO_MANA_01.3DS", 128, 2097152, 0, 0, 0, 0},
    {"ITPO_MANA_02", "ITPO_MANA_02.3DS", 128, 2097152, 0, 0, 0, 0},
    {"ITPO_MANA_03", "ITPO_MANA_03.3DS", 128, 2097152, 0, 0, 0, 0},
    {"ITPO_MANA_ADDON_04", "ITPO_MANA_03.3DS", 128, 2097152, 0, 0, 0, 0},
    {"ITPO_MEGADRINK", "ITPO_MEGADRINK.3DS", 128, 2097152, 0, 0, 0, 0},
    {"ITPO_PERM_DEX", "ITPO_PERM_DEX.3DS", 128, 2097152, 0, 0, 0, 0},
    {"ITPO_PERM_HEALTH", "ITPO_PERM_HEALTH.3DS", 128, 2097152, 0, 0, 0, 0},
    {"ITPO_PERM_MANA", "ITPO_PERM_MANA.3DS", 128, 2097152, 0, 0, 0, 0},
    {"ITPO_PERM_STR", "ITPO_PERM_STR.3DS", 128, 2097152, 0, 0, 0, 0},
    {"ITPO_SPEED", "ITPO_SPEED.3DS", 128, 2097152, 0, 0, 0, 0},
    {"ITRW_ADDON_FIREARROW", "ITRW_ARROW.3DS", 8, 0, 0, 0, 0, 0},
    {"ITRW_ADDON_MAGICARROW", "ITRW_ARROW.3DS", 8, 0, 0, 0, 0, 0},
    {"ITRW_ADDON_MAGICBOLT", "ITRW_BOLT.3DS", 8, 0, 0, 0, 0, 0},
    {"ITRW_ARROW", "ITRW_ARROW.3DS", 8, 0, 0, 0, 0, 0},
    {"ITRW_BOLT", "ITRW_BOLT.3DS", 8, 0, 0, 0, 0, 0},
    {"ITRW_BOW_H_01", "ITRW_BOW_H_01.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_H_01_V1", "ITRW_BOW_H_01.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_H_02", "ITRW_BOW_H_02.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_H_02_V1", "ITRW_BOW_H_02.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_H_03", "ITRW_BOW_H_03.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_H_03_V1", "ITRW_BOW_H_03.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_H_04", "ITRW_BOW_H_04.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_H_04_V1", "ITRW_BOW_H_04.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_L_01", "ITRW_BOW_L_01.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_L_01_V1", "ITRW_BOW_L_01.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_L_02", "ITRW_BOW_L_02.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_L_02_V1", "ITRW_BOW_L_02.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_L_03", "ITRW_BOW_M_01.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_L_03_V1", "ITRW_BOW_M_01.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_L_04", "ITRW_BOW_M_02.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_L_04_V1", "ITRW_BOW_M_02.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_M_01", "ITRW_BOW_M_01.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_M_01_V1", "ITRW_BOW_M_01.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_M_02", "ITRW_BOW_M_02.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_M_02_V1", "ITRW_BOW_M_02.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_M_03", "ITRW_BOW_M_03.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_M_03_V1", "ITRW_BOW_M_03.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_M_04", "ITRW_BOW_M_04.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_BOW_M_04_V1", "ITRW_BOW_M_04.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_CROSSBOW_H_01", "ITRW_CROSSBOW_H_01.MMS", 4, 1048576, 0, 0, 0, 0},
    {"ITRW_CROSSBOW_H_01_V1", "ITRW_CROSSBOW_H_01.MMS", 4, 1048576, 0, 0, 0, 0},
    {"ITRW_CROSSBOW_H_02", "ITRW_CROSSBOW_H_02.MMS", 4, 1048576, 0, 0, 0, 0},
    {"ITRW_CROSSBOW_H_02_V1", "ITRW_CROSSBOW_H_02.MMS", 4, 1048576, 0, 0, 0, 0},
    {"ITRW_CROSSBOW_L_01", "ITRW_CROSSBOW_L_01.MMS", 4, 1048576, 0, 0, 0, 0},
    {"ITRW_CROSSBOW_L_01_V1", "ITRW_CROSSBOW_L_01.MMS", 4, 1048576, 0, 0, 0, 0},
    {"ITRW_CROSSBOW_L_02", "ITRW_CROSSBOW_L_02.MMS", 4, 1048576, 0, 0, 0, 0},
    {"ITRW_CROSSBOW_L_02_V1", "ITRW_CROSSBOW_L_02.MMS", 4, 1048576, 0, 0, 0, 0},
    {"ITRW_CROSSBOW_M_01", "ITRW_CROSSBOW_M_01.MMS", 4, 1048576, 0, 0, 0, 0},
    {"ITRW_CROSSBOW_M_01_V1", "ITRW_CROSSBOW_M_01.MMS", 4, 1048576, 0, 0, 0, 0},
    {"ITRW_CROSSBOW_M_02", "ITRW_CROSSBOW_M_02.MMS", 4, 1048576, 0, 0, 0, 0},
    {"ITRW_CROSSBOW_M_02_V1", "ITRW_CROSSBOW_M_02.MMS", 4, 1048576, 0, 0, 0, 0},
    {"ITRW_MIL_CROSSBOW", "ITRW_MIL_CROSSBOW.MMS", 4, 1048576, 0, 0, 0, 0},
    {"ITRW_MIL_CROSSBOW_V1", "ITRW_MIL_CROSSBOW.MMS", 4, 1048576, 0, 0, 0, 0},
    {"ITRW_SLD_BOW", "ITRW_SLD_BOW.MMS", 4, 524288, 0, 0, 0, 0},
    {"ITRW_SLD_BOW_V1", "ITRW_SLD_BOW.MMS", 4, 524288, 0, 0, 0, 0},
};
inline constexpr Model addon_overrides[]{
    {"ITAT_DRAGONEGG_MIS", "ITAT_DRAGONEGG.3DS", 1, 0, 0, 0, 0, 0},
    {"ITMW_ELBASTARDO", "ITMW_065_1H_SWORD_BASTARD_03.3DS", 2, 32768, 0, 0, 0, 0},
    {"ITPO_MEGADRINK", "ITPO_PERM_MANA.3DS", 128, 2097152, 0, 0, 0, 0},
};
inline const Model* model_for(const char* name, bool addon) noexcept {
  if (name && addon)
    for (const auto& model : addon_overrides)
      if (!std::strcmp(name, model.instance))
        return &model;
  if (name)
    for (const auto& model : models)
      if (!std::strcmp(name, model.instance))
        return &model;
  return nullptr;
}
struct Picture {
  const Model* model{};
  std::int64_t amount{};
  bool operator==(const Picture& other) const noexcept {
    return model == other.model && amount == other.amount;
  }
};
using Pictures = std::array<Picture, 3>;
inline const Model* target_model(const crafting_catalog::Descriptor& d, int symbol) noexcept {
  for (const auto& target : d.targets)
    if (target.symbol == symbol)
      return model_for(target.name, d.dndr_recipe || (d.tobacco && d.id >= 0xd000));
  return nullptr;
}
inline Pictures recipe_pictures(const CraftingState& selected, unsigned quantity) noexcept {
  Pictures result{};
  const auto* d = crafting_catalog::find(selected.id);
  if (!d || !quantity || selected.target_count > selected.materials.size())
    return result;
  const auto outputs =
      crafting_catalog::outputs_for(*d, selected.branch_known, selected.branch_value);
  if (!outputs.count)
    return result;
  const auto& product = outputs[0];
  result[0] = {target_model(*d, product.symbol), std::int64_t{product.units} * quantity};
  std::size_t next = 1;
  for (std::size_t i = 0; i < selected.target_count && next < result.size(); ++i) {
    const auto& row = selected.materials[i];
    if (row.unit_cost)
      if (const auto* model = target_model(*d, row.symbol))
        result[next++] = {model, -crafting_amount_preview(row, quantity).required};
  }
  return result;
}
} // namespace ubc::menu_design
