-- ============================================================
--  JSMenu_2025_2027.ms - Menueeintrag ab 3ds Max 2025
--
--  Ab 2025 entstehen Menues nur im Callback #cuiRegisterMenus
--  (CuiMenuManager). Laeuft als PRE-Start-up-Skript, sonst meldet
--  sich der Callback zu spaet an (Lehre aus dem SWBF2 Import).
--  647394 = Action-Table der MacroScripts; permanentId = Makro`Kategorie.
--  Eigene GUIDs - sie duerfen mit keinem anderen Paket kollidieren.
-- ============================================================
(
  local sSubMenuGuid = "7B6B7662-B4C4-49D2-93C3-CABCD46101D6"
  local sActionGuid  = "FDF7938F-9C87-48D6-B959-BD79FCC72507"
  local sAnimGuid    = "088D5291-B2C9-4C5E-99FF-FD28528F6104"

  fn JSRegisterMenu =
  (
    local mgr = callbacks.notificationParam()
    if (mgr != undefined) then
    (
      try
      (
        local mnuSub = mgr.mainMenuBar.CreateSubMenu sSubMenuGuid "Jedi Survivor Tool"
        if (mnuSub != undefined) then
        (
          mnuSub.CreateAction sActionGuid 647394 "JSImport_Open`Jedi Survivor Tool"
          mnuSub.CreateAction sAnimGuid 647394 "JSImport_Anim`Jedi Survivor Tool"
        )
        else
          format "[JediSurvivor] CreateSubMenu returned undefined - GUID already taken?\n"
      )
      catch (format "[JediSurvivor] menu could not be created: %\n" (getCurrentException()))
    )
  )

  callbacks.removeScripts id:#jsImportMenu
  callbacks.addScript #cuiRegisterMenus JSRegisterMenu id:#jsImportMenu
)
