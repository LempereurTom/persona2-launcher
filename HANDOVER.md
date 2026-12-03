# État (2026-12-03) — à reprendre
Code C++ du launcher écrit (launcher/src), JAMAIS compilé encore. Reste :
1. i18n : ajouter les clés nouvelles (e_*, v_soft, g_win, g_scale, g_filter, g_xbrz, g_hud, a_mute, a_quality, k_prompt, k_hints, b_0..b_15, ad_discord, l_recomp, l_data, l_sub, w_last, w_need_is/ep, w_switchgame, w_other, w_encrypted, w_chd, w_notpsp, w_unknown, w_cancelled, p_iso, p_missing, p_unavail, p_yourdisc, q_dl_lic, s_exe, s_needbuild, cr_pads, v_*…) dans les 6 JSON ; t_import doit utiliser {n}/{s}.
2. Compiler (MSYS2 UCRT64 : cmake -G Ninja, SDL3/SDL3_ttf/nlohmann_json installés), corriger les erreurs.
3. README FR/EN, CI .github/workflows (MSYS2), gh repo create LempereurTom/persona2-launcher --private, push.
4. Tester : --check, UI, lancer EP FR (profiles/p2ep/game) et IS FR (profiles/p2is/game_fr).
5. Mettre à jour PLAN.md (D/E).
