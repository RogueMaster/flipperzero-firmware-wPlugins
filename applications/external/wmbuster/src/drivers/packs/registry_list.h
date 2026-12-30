/* The single source of truth for which drivers ship in the app, and in which
 * driver pack (a .fal, loaded only while a meter's page is open).
 *
 * Adding a new meter is one line here: DRV(PACK, driver). Order matters
 * when MVT lists overlap: the first matching driver wins. Specific (M,V,T)
 * tuples come first; brand-wide wildcards (version or medium 0xFF in the
 * driver's MVT list) come later, so they only match when no specialised
 * driver does.
 *
 * A pack holds every driver of its manufacturers, as only one pack is asked:
 * the one wmbus_pack_of (route.c) names for the manufacturer. All codes that
 * route.c does not list belong to MISC. A driver whose MVT list names
 * manufacturers of two packs goes into both: DRV2(PACK, PACK, driver).
 * tests/test_packs.c checks that.
 *
 * No include guard: registry.c and pack.h include it with their own DRV. */

/* --- Compact-frame, manufacturer-specific (highest priority) --- */
DRV(TECHEM, wmbus_drv_techem_fhkv)
DRV(TECHEM, wmbus_drv_techem_mkradio3)
DRV(TECHEM, wmbus_drv_techem_mkradio4)
DRV2(TECHEM, DIEHL, wmbus_drv_techem_mkradio4a)
DRV(TECHEM, wmbus_drv_techem_fmradio4)
DRV(TECHEM, wmbus_drv_techem_compact5)
DRV(TECHEM, wmbus_drv_techem_vario)
DRV(TECHEM, wmbus_drv_techem_tsd2)
DRV(TECHEM, wmbus_drv_techem_smoke)
DRV2(QUNDIS, BMETERS, wmbus_drv_qundis_hca)
DRV(QUNDIS, wmbus_drv_ista_hca)
DRV(QUNDIS, wmbus_drv_ista_heat)
DRV(QUNDIS, wmbus_drv_ista_water)
DRV(QUNDIS, wmbus_drv_brunata_hca)
DRV(DIEHL, wmbus_drv_diehl_izar)

/* RE'd drivers — these provide custom decoders that emit real
 * fields, so place them before the brand-wide OMS-walker entries
 * below to win on (M,V,T) ties. */
DRV(BMETERS, wmbus_drv_bmeters_hydrodigit)
DRV(BMETERS, wmbus_drv_engelmann_hydroclima)
DRV(BMETERS, wmbus_drv_bm_hydroclima_v34)
DRV(BMETERS, wmbus_drv_sontex_rfmtx1)
DRV(BMETERS, wmbus_drv_zenner0b)
DRV(APATOR, wmbus_drv_apator_na1)
DRV(TECHEM, wmbus_drv_techem_mkradio3a)
DRV(MISC, wmbus_drv_gwf_water)

/* --- OMS-walker drivers, organised by manufacturer (alphabetical
 * within each block; specific tuples first, brand-wide fallbacks
 * inside each driver's MVT list). --- */

/* Diehl */
DRV(DIEHL, wmbus_drv_diehl_hydrus)
DRV(DIEHL, wmbus_drv_diehl_sharky)
DRV(DIEHL, wmbus_drv_diehl_aerius)
DRV(DIEHL, wmbus_drv_diehl_water)

/* Kamstrup — MULTICAL 21 before the flowIQ wildcards. */
DRV(KAMSTRUP, wmbus_drv_kamstrup_multical21)
DRV(KAMSTRUP, wmbus_drv_kamstrup_multical)
DRV(KAMSTRUP, wmbus_drv_kamstrup_flowiq)
DRV(KAMSTRUP, wmbus_drv_kamstrup_omnipower)
DRV(KAMSTRUP, wmbus_drv_kamstrup_kampress)

/* Sensus */
DRV(MISC, wmbus_drv_sensus_iperl)
DRV(MISC, wmbus_drv_sensus_pollucom)
DRV(MISC, wmbus_drv_sensus_spx)

/* Itron / Actaris */
DRV(MISC, wmbus_drv_itron_water)
DRV(MISC, wmbus_drv_itron_heat)
DRV(MISC, wmbus_drv_itron_gas)
DRV(MISC, wmbus_drv_itron_hca)

/* Apator family (incl. amiplus, NES, DEV electric rebadges) */
DRV(APATOR, wmbus_drv_apator_amiplus)
DRV(APATOR, wmbus_drv_apator_162)
DRV(APATOR, wmbus_drv_apator_172)
DRV(APATOR, wmbus_drv_apator_08)
DRV(APATOR, wmbus_drv_apator_na1_oms)
DRV(APATOR, wmbus_drv_apator_op041a)
DRV(APATOR, wmbus_drv_apator_elf)
DRV(APATOR, wmbus_drv_apator_hca)
DRV(APATOR, wmbus_drv_apator_eitn40)
DRV(APATOR, wmbus_drv_apator_ultrimis)
DRV(APATOR, wmbus_drv_apator_aquastream)

/* Qundis (water/heat/smoke; HCA already listed above) */
DRV(QUNDIS, wmbus_drv_qundis_water)
DRV(QUNDIS, wmbus_drv_qundis_heat)
DRV(QUNDIS, wmbus_drv_qundis_smoke)

/* Engelmann */
DRV(BMETERS, wmbus_drv_engelmann_sensostar)
DRV(BMETERS, wmbus_drv_brunatawm) /* DWZ,01,06 before waterstarm DWZ,*,* */
DRV(BMETERS, wmbus_drv_waterstarm) /* EFE,03/70,07 before EFE,*,07 */
DRV(BMETERS, wmbus_drv_engelmann_faw)
DRV(BMETERS, wmbus_drv_engelmann_hcae2)

/* Zenner / ZRI */
DRV(BMETERS, wmbus_drv_zenner_c5isf) /* ZRI,88,07 before minomess ZRI,*,07 */
DRV(BMETERS, wmbus_drv_zenner_uiws) /* ZRI,99,07 before minomess ZRI,*,07 */
DRV(BMETERS, wmbus_drv_zenner_minomess)
DRV(BMETERS, wmbus_drv_zenner_hca)

/* BMeters */
DRV(BMETERS, wmbus_drv_bm_iwmtx5)
DRV(BMETERS, wmbus_drv_bm_hydrocalm3)
DRV(BMETERS, wmbus_drv_bm_hydrocalm4)
DRV(BMETERS, wmbus_drv_bm_hydroclima)
DRV(BMETERS, wmbus_drv_bm_rfmamb)

/* Elster / Sontex / Aquametro / Maddalena */
DRV(MISC, wmbus_drv_elster)
DRV(MISC, wmbus_drv_sontex_868)
DRV(MISC, wmbus_drv_sontex_supercal)
DRV(MISC, wmbus_drv_sontex_supercom)
DRV(MISC, wmbus_drv_sontex_water)
DRV(APATOR, wmbus_drv_aquametro_topas)
DRV(APATOR, wmbus_drv_aquametro_calec)
DRV(APATOR, wmbus_drv_topaseskr2)
DRV(MISC, wmbus_drv_maddalena_evo868) /* MAD,50,07 before MAD,*,07 */
DRV(MISC, wmbus_drv_maddalena_water)
DRV(MISC, wmbus_drv_maddalena_microclima)

/* Landis+Gyr / Landis+Staefa */
DRV(MISC, wmbus_drv_lg_ultraheat)
DRV(QUNDIS, wmbus_drv_lse_water)
DRV(QUNDIS, wmbus_drv_qheat5)

/* Smart electricity meters */
DRV(MISC, wmbus_drv_abb_b23)
DRV(MISC, wmbus_drv_ebzwmbe)
DRV(MISC, wmbus_drv_emh_ehzp)
DRV(MISC, wmbus_drv_esys_wm)
DRV2(KAMSTRUP, MISC, wmbus_drv_em24)
DRV(MISC, wmbus_drv_iem3000)
DRV(MISC, wmbus_drv_ime)
DRV(MISC, wmbus_drv_eltako)
DRV(MISC, wmbus_drv_gransystems)
DRV(APATOR, wmbus_drv_develco)
DRV(MISC, wmbus_drv_ebeco500)
DRV(MISC, wmbus_drv_sanxing)
DRV(MISC, wmbus_drv_iometer)
DRV(MISC, wmbus_drv_xeeny)

/* Sensors */
DRV(MISC, wmbus_drv_lansendw)
DRV(MISC, wmbus_drv_lansenth)
DRV(MISC, wmbus_drv_lansenpu)
DRV(MISC, wmbus_drv_lansenrp)
DRV(MISC, wmbus_drv_lansensm)
DRV(MISC, wmbus_drv_munia)
DRV(MISC, wmbus_drv_piigth)
DRV(MISC, wmbus_drv_cma10w) /* ELV,03,1B before elvsense ELV,*,* */
DRV(MISC, wmbus_drv_cma12w) /* ELV,1F/20,1B, likewise */
DRV(MISC, wmbus_drv_elvsense)
DRV(MISC, wmbus_drv_ei6500)
DRV(MISC, wmbus_drv_piktemp)
DRV(MISC, wmbus_drv_pikvolt)
DRV(MISC, wmbus_drv_hagersmoke)

/* Long-tail vendors */
DRV(MISC, wmbus_drv_addgrup_wmp)
DRV(MISC, wmbus_drv_aventies)
DRV(MISC, wmbus_drv_unismart)
DRV(MISC, wmbus_drv_eurisii)
DRV(MISC, wmbus_drv_gwf)
DRV(MISC, wmbus_drv_elr)
DRV(MISC, wmbus_drv_werhle)
DRV(MISC, wmbus_drv_watertech)
DRV(MISC, wmbus_drv_weh)
DRV(MISC, wmbus_drv_axis)
DRV(MISC, wmbus_drv_kadenwater) /* VIP/ECM,01,07 before VIP,*,* and ECM,*,* */
DRV(MISC, wmbus_drv_vipa_kaden)
DRV(MISC, wmbus_drv_padpulsm2) /* REL,50,* before the Relay wildcard */
DRV(MISC, wmbus_drv_relay)
DRV(MISC, wmbus_drv_picoflux)
DRV(MISC, wmbus_drv_fiotech)
DRV(DIEHL, wmbus_drv_sappel)
DRV(DIEHL, wmbus_drv_hydrometer)
DRV(MISC, wmbus_drv_bfw_radio)
DRV(MISC, wmbus_drv_actislink)
DRV(MISC, wmbus_drv_baylanheat)
DRV(MISC, wmbus_drv_janzeregister)
DRV(MISC, wmbus_drv_joyh100)
DRV(MISC, wmbus_drv_metrona_hca)
DRV(MISC, wmbus_drv_trinnityheat)
DRV(MISC, wmbus_drv_kayonwater)
DRV(MISC, wmbus_drv_pipersberggas)
DRV(MISC, wmbus_drv_ornwater)

/* Brand-wide fallback for legacy Landis+Gyr codes that no
 * specific driver claims. Place last so specialised drivers
 * win on (M,V,T) ties. */
DRV(MISC, wmbus_drv_lg_fallback)
