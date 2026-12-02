/* Physical layout is platform-specific; project/preset payloads stay portable. */
#pragma once
#ifdef CT_FELUCCA
#define CT_STORE_ARENA 102400U
#define CT_STORE_BLOCKS 191U
#define CT_STORE_LIBRARY 204800U
#define CT_STORE_PREFS 466944U
#define CT_STORE_OWNER 475136U
#define CT_STORE_REQUIRED 479232U
#else
#define CT_STORE_ARENA 131072U
#define CT_STORE_BLOCKS 254U
#define CT_STORE_LIBRARY 262144U
#define CT_STORE_PREFS 524288U
#define CT_STORE_OWNER 532480U
#define CT_STORE_REQUIRED 536576U
#endif
_Static_assert(1024U+CT_STORE_BLOCKS*512U<=CT_STORE_ARENA,"Project blocks must fit arena");
_Static_assert(CT_STORE_LIBRARY==2U*CT_STORE_ARENA,"Project/preset separation");
_Static_assert(CT_STORE_PREFS==CT_STORE_LIBRARY+16U*2U*8192U,"Keep all 16 preset A/B slots");
_Static_assert(CT_STORE_OWNER==CT_STORE_PREFS+8192U,"Preferences A/B separation");
_Static_assert(CT_STORE_REQUIRED==CT_STORE_OWNER+4096U,"Ownership sector separation");
