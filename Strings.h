// UI text for R AppMarket in six languages, picked at startup from the
// first language in Locale preferences this table covers (same approach
// RSMB uses) -- falls back to English.
#ifndef RAPPMARKET_STRINGS_H
#define RAPPMARKET_STRINGS_H

#include <LocaleRoster.h>
#include <Message.h>
#include <String.h>

namespace rappmarket {

enum StringKey {
	kWindowTitle = 0,
	kLoading,
	kFetchingList,
	kCouldNotReach,
	kPackagesCount,   // "%d packages"
	kPackagesCountCapped, // "Showing %d of %d packages" -- shown, then total matched
	kSearchLabel,
	kInstalled,       // label inside the rounded "installed" row badge
	kInstall,
	kUninstall,
	kInstalling,      // "Installing %s..."
	kRemoving,        // "Removing %s..."
	kInstallingShort, // per-row button label while that row's install is in flight
	kRemovingShort,   // per-row button label while that row's uninstall is in flight
	kInstalledDone,   // "%s: installed."
	kRemovedDone,     // "%s: removed."
	kFailed,          // "%s: failed -- see Terminal/pkgman for details."
	kFilterLabel,
	kFilterAllRepos,
	kSortLabel,
	kSortByName,
	kSortByRepo,
	kNoDescription,
	kMenuFile,             // "File" menu title
	kMenuQuit,             // "Quit" menu item
	kMenuRepos,            // "Repos" menu title
	kMenuAddRepo,          // "Add Repo..." menu item
	kMenuRemoveRepo,       // "Remove Repo" submenu title
	kMenuRemoveRepoEmpty,  // disabled placeholder when there are no custom repos
	kAddRepoWindowTitle,
	kAddRepoURLLabel,
	kAddRepoButton,
	kCancelButton,
	kAddDesktopIconQuestion, // "Add \"%s\" to the Desktop?" -- asked after a successful install
	kNoButton,
	kAddToDesktopButton,
	kShowLabel,            // "Show:" -- the all/installed/updates filter
	kShowAll,
	kShowInstalled,
	kShowUpdates,          // "Updates (%d)"
	kUpdate,               // per-row button
	kUpdatingShort,        // per-row button label while that row's update runs
	kUpdating,             // "Updating %s..."
	kUpdatedDone,          // "%s: updated."
	kUpdateBadge,          // label inside the orange row badge
	kUpdateAll,            // "Update all (%d)"
	kCheckingUpdates,
	kUpdatesAvailable,     // "%d updates available"
	kUpToDate,
	kInstalledVersion,     // "Installed version: %s"
	kAvailableVersion,     // "Available version: %s"
	kMenuCheckUpdates,
	kMenuBundles,          // "Bundles" menu title: recommended sets
	kMenuBundlesEmpty,     // disabled placeholder when no bundle applies
	kBundleToInstall,      // "To install (%d):"
	kBundleAlreadyInstalled, // "Already installed (%d):"
	kBundleAllInstalled,
	kBundleInstallButton,
	kOKButton,
	kAddingRepo,           // "Adding the repository %s..." (install log)
	kSigChecking,          // install log, before a job
	kSigVerified,          // status line under the list
	kSigFailed,            // status line under the list
	kSigFailedAlert,       // "...%s could not be verified:\n%s..." -- repo, reason
	kSigReasonDownload,
	kSigReasonSignature,
	kSigReasonIndex,
	kSigReasonFile,        // "The downloaded %s does not match..." -- file name
	kStopped,              // "%s: not changed." -- a job that was refused
	kSigChangedDuringUpdate, // the index pkgman update fetched is not the signed one
	kPlanChecking,         // install log, before a job
	kGuardRefused,         // "...these changes...:\n\n%s\n\nNothing..." -- pkgman's lines
	kGuardNoPlan,          // "pkgman could not work out the changes...%s" -- its output
	kRevert,               // "Revert to %s" -- button, with the older version
	kRevertButton,         // "Revert" -- the confirmation's button, the idle button
	kReverting,            // "Reverting %s..."
	kRevertingShort,       // per-row button label while that row's revert runs
	kRevertedDone,         // "%s: reverted to the previous version."
	kRevertQuestion,       // "Revert %s from version %s to %s?..." -- name, now, older
	kPreviousVersion,      // "Previous version kept by the system: %s"
	kCouldNotReachBecause, // "Could not reach the repository: %s" -- a kCause* below
	kCauseNoCurl,
	kCauseDNS,
	kCauseTLS,
	kCauseNetwork,
	kCauseHTTP,            // "...HTTP error %s" -- the status code
	kCauseOther,           // "curl failed (exit status %s)"
	kSigReasonNoOpenssl,
	kSigNoOpenssl,         // status line under the list
	kAlreadyNewer,         // "%s %s is already installed, newer than ... %s." -- name, installed, repo's
	kAlreadySame,          // "%s %s is already installed, the same version..." -- name, installed
	kNothingChanged,
	kGuardCrashed,         // "pkgman crashed before...:\n\n%s" -- its output
	kSigVerifiedBackup,    // status line: verified with the backup key
	kMenuHistory,          // "History" menu item
	kHistoryWindowTitle,
	kHistoryRevertButton,  // "Revert to before this"
	kHistoryEmpty,
	kHistoryResultOK,
	kHistoryResultFailed,
	kHistoryResultRefused,
	kHistoryNotInstalled,  // in place of a version
	kHistoryNoKeptFile,    // "...did not keep %s %s..." -- name, version
	kHistoryAlreadyThere,  // "%s is already at version %s." -- name, version
	kHistoryNotBefore,     // "%s was not installed before this change..." -- name
	kHistoryCanRevert,     // "...kept %s %s..." -- name, version
	kHistoryBusy,
	kChangelogTitle,       // "What's new:" above an update's changelog
	kChangelogSigned,      // below it: the changelog matched the signed list
	kInstalledSize,        // "Installed: %s" -- a size
	kDownloadSize,         // "Download: %s" -- a size
	kRepoBadgeUnsigned,    // warning badge: no signature R AppMarket can check
	kRepoWarnUnsigned,     // "%s has no signature..." -- repo host
	kRepoWarnHttp,         // "%s is reached over plain http..." -- repo host
	kRepoUseAnyway,
	kRepoUseButton,
	kMenuSystemCheck,      // "System check..." menu item (File)
	kDoctorWindowTitle,
	kDoctorRunButton,      // "Check again"
	kDoctorFixButton,      // "Clean up..." -- renku-doctor --fix, after asking
	kDoctorIgnoreButton,   // "Ignore..." -- adds the selected warning to the keep list
	kDoctorQuick,          // checkbox: renku-doctor --quick
	kDoctorChecking,       // "Checking the system... %d findings so far"
	kDoctorCleaning,
	kDoctorSummary,        // "Problems: %d, warnings: %d" -- FAIL, WARN
	kDoctorAllClear,
	kDoctorQuickNote,      // appended to the summary after a --quick run
	kDoctorStopped,        // "...stopped before it finished (exit status %d)."
	kDoctorMissing,
	kDoctorGroupFail,      // list group headings, "(%d)" the count
	kDoctorGroupWarn,
	kDoctorGroupInfo,
	kDoctorGroupSkip,
	kDoctorGroupOK,
	kDoctorSelectHint,
	kDoctorSection,        // "Section: %s"
	kDoctorWhatToDo,
	kDoctorCanIgnore,      // "\"Ignore...\" adds %s to ..." -- the keep line
	kDoctorCanFix,
	kDoctorFixQuestion,    // "...:\n\n%s\n\n..." -- the list of what moves
	kDoctorFixShadow,      // "Older non-packaged file: %s"
	kDoctorFixTransaction, // "Leftover of an interrupted install: %s (...)"
	kDoctorFixReports,     // "Crash reports on the Desktop: %s"
	kDoctorFixGo,
	kDoctorFixMoved,       // "Moved %d item(s)...They are in:"
	kDoctorFixUndo,
	kDoctorFixNothing,
	kDoctorFixNotMoved,
	kDoctorIgnoreQuestion, // "...?\n\n%s\n\nFile: %s\n\n..." -- line, keep file
	kDoctorIgnoreGo,
	kDoctorIgnoreFailed,   // "Could not write %s." -- the keep file
	kDoctorOutput,         // "Other output:"
	kRepoNotice,           // "Notice from %s:" -- repo URL, above its signed notice
	kMenuDiskUsage,  // "Disk usage..." menu item (File)
	kDiskWindowTitle,
	kDiskMeasuring,
	kDiskSummary,  // "%s in all: packages %s, settings %s, cache %s" -- four sizes, in this order
	kDiskFreeSpace,
	kDiskVolume,  // "%s: %s free of %s" -- volume, free, capacity
	kDiskColName,  // column headings
	kDiskColFile,
	kDiskColSettings,
	kDiskColCache,
	kDiskColLastUsed,
	kDiskTagSystem,  // row tags
	kDiskTagSelf,
	kDiskTagHome,
	kDiskTagLeftover,
	kDiskUsedRecent,  // "recent #%d" -- Last used column
	kDiskUsedData,  // "%s (data)" -- a date
	kDiskUsedPackage,  // "%s (package)" -- a date
	kDiskUsedUnknown,
	kDiskSourceRecent,  // detail panel: where "last used" comes from
	kDiskSourceDataToo,
	kDiskSourceData,
	kDiskSourcePackage,
	kDiskSourceUnknown,
	kDiskDetailFile,  // "Package file: %s (%s)" -- path, size
	kDiskDetailSettings,  // "Settings (%s):" -- size
	kDiskDetailCache,
	kDiskDetailNotThere,
	kDiskDetailUnknownData,
	kDiskProtectedSystem,
	kDiskProtectedSelf,
	kDiskLeftoverNote,
	kDiskInHome,
	kDiskRefreshButton,
	kDiskClearCacheButton,
	kDiskDeleteSettingsButton,
	kDiskUninstallButton,
	kDiskClearCacheQuestion,  // "...%s (%s)?\n\n%s..." -- name, size, the paths
	kDiskClearCacheGo,
	kDiskDeleteSettingsQuestion,  // "...%s (%s)...\n\n%s..." -- name, size, the paths
	kDiskDeleteSettingsGo,
	kDiskUninstallQuestion,  // "Uninstall %s (%s)?..." -- name, size
	kDiskQuitFirst,
	kDiskDeleted,  // "%s: deleted %s." -- name, size
	kDiskDeleteFailed,
	kDiskBusy,
	kDiskUninstalling,
	kDiskSelectHint,
	kDiskNeededBySystem,
	kDiskNeededBy,  // "Needed by %s..." -- package names
	kStringCount
};

// Order: en, ko, ja, it, fr, es
static const char* kTable[kStringCount][6] = {
	/* kWindowTitle    */ {"R AppMarket", "R AppMarket", "R AppMarket", "R AppMarket", "R AppMarket", "R AppMarket"},
	/* kLoading        */ {"Loading...", "불러오는 중...", "読み込み中...", "Caricamento...", "Chargement...", "Cargando..."},
	/* kFetchingList    */ {"Fetching package list...", "패키지 목록을 가져오는 중...", "パッケージ一覧を取得中...", "Recupero elenco pacchetti...", "Récupération de la liste des paquets...", "Obteniendo la lista de paquetes..."},
	/* kCouldNotReach  */ {"Could not reach the repository.", "저장소에 연결할 수 없습니다.", "リポジトリに接続できませんでした。", "Impossibile raggiungere il repository.", "Impossible de joindre le dépôt.", "No se pudo contactar con el repositorio."},
	/* kPackagesCount  */ {"%d packages", "패키지 %d개", "%d個のパッケージ", "%d pacchetti", "%d paquets", "%d paquetes"},
	/* kPackagesCountCapped */ {"Showing %d of %d packages", "%d개 표시 중 (전체 %d개)", "%d件表示中 (全%d件)", "Mostrati %d di %d pacchetti", "Affichage de %d sur %d paquets", "Mostrando %d de %d paquetes"},
	/* kSearchLabel    */ {"Search:", "검색:", "検索:", "Cerca:", "Recherche :", "Buscar:"},
	/* kInstalled      */ {"installed", "설치됨", "インストール済み", "installato", "installé", "instalado"},
	/* kInstall        */ {"Install", "설치", "インストール", "Installa", "Installer", "Instalar"},
	/* kUninstall      */ {"Uninstall", "제거", "アンインストール", "Disinstalla", "Désinstaller", "Desinstalar"},
	/* kInstalling     */ {"Installing %s...", "%s 설치 중...", "%sをインストール中...", "Installazione di %s...", "Installation de %s...", "Instalando %s..."},
	/* kRemoving       */ {"Removing %s...", "%s 제거 중...", "%sを削除中...", "Rimozione di %s...", "Suppression de %s...", "Eliminando %s..."},
	/* kInstallingShort */ {"Installing...", "설치 중...", "インストール中...", "Installazione...", "Installation...", "Instalando..."},
	/* kRemovingShort   */ {"Removing...", "제거 중...", "削除中...", "Rimozione...", "Suppression...", "Eliminando..."},
	/* kInstalledDone  */ {"%s: installed.", "%s: 설치됨.", "%s: インストール完了。", "%s: installato.", "%s : installé.", "%s: instalado."},
	/* kRemovedDone    */ {"%s: removed.", "%s: 제거됨.", "%s: 削除完了。", "%s: rimosso.", "%s : supprimé.", "%s: eliminado."},
	/* kFailed         */ {"%s: failed -- see Terminal/pkgman for details.", "%s: 실패했습니다 -- 자세한 내용은 Terminal/pkgman을 확인하세요.", "%s: 失敗しました -- 詳細はTerminal/pkgmanを確認してください。", "%s: non riuscito -- vedi Terminal/pkgman per i dettagli.", "%s : échec -- voir Terminal/pkgman pour plus de détails.", "%s: fallo -- consulte Terminal/pkgman para más detalles."},
	/* kFilterLabel    */ {"Repo:", "저장소:", "リポジトリ:", "Repository:", "Dépôt :", "Repositorio:"},
	/* kFilterAllRepos */ {"All repos", "모든 저장소", "すべてのリポジトリ", "Tutti i repository", "Tous les dépôts", "Todos los repositorios"},
	/* kSortLabel      */ {"Sort:", "정렬:", "並べ替え:", "Ordina:", "Trier :", "Ordenar:"},
	/* kSortByName     */ {"Package name", "패키지 이름", "パッケージ名", "Nome pacchetto", "Nom du paquet", "Nombre del paquete"},
	/* kSortByRepo     */ {"Repo", "저장소", "リポジトリ", "Repository", "Dépôt", "Repositorio"},
	/* kNoDescription  */ {"No description available.", "설명이 없습니다.", "説明はありません。", "Nessuna descrizione disponibile.", "Aucune description disponible.", "No hay descripción disponible."},
	/* kMenuFile            */ {"File", "파일", "ファイル", "File", "Fichier", "Archivo"},
	/* kMenuQuit            */ {"Quit", "종료", "終了", "Esci", "Quitter", "Salir"},
	/* kMenuRepos           */ {"Repos", "저장소", "リポジトリ", "Repository", "Dépôts", "Repositorios"},
	/* kMenuAddRepo         */ {"Add Repo...", "저장소 추가...", "リポジトリを追加...", "Aggiungi repository...", "Ajouter un dépôt...", "Añadir repositorio..."},
	/* kMenuRemoveRepo      */ {"Remove Repo", "저장소 삭제", "リポジトリを削除", "Rimuovi repository", "Supprimer un dépôt", "Eliminar repositorio"},
	/* kMenuRemoveRepoEmpty */ {"No custom repos", "추가한 저장소 없음", "追加したリポジトリなし", "Nessun repository personalizzato", "Aucun dépôt personnalisé", "Sin repositorios personalizados"},
	/* kAddRepoWindowTitle  */ {"Add Repository", "저장소 추가", "リポジトリの追加", "Aggiungi repository", "Ajouter un dépôt", "Añadir repositorio"},
	/* kAddRepoURLLabel     */ {"Repository URL:", "저장소 URL:", "リポジトリURL:", "URL del repository:", "URL du dépôt :", "URL del repositorio:"},
	/* kAddRepoButton       */ {"Add", "추가", "追加", "Aggiungi", "Ajouter", "Añadir"},
	/* kCancelButton        */ {"Cancel", "취소", "キャンセル", "Annulla", "Annuler", "Cancelar"},
	/* kAddDesktopIconQuestion */ {"Add \"%s\" to the Desktop?", "\"%s\"을(를) 데스크탑에 추가할까요?", "\"%s\" をデスクトップに追加しますか?", "Aggiungere \"%s\" alla Scrivania?", "Ajouter \"%s\" au Bureau ?", "¿Añadir \"%s\" al Escritorio?"},
	/* kNoButton            */ {"No", "아니요", "いいえ", "No", "Non", "No"},
	/* kAddToDesktopButton  */ {"Add to Desktop", "데스크탑에 추가", "デスクトップに追加", "Aggiungi alla Scrivania", "Ajouter au Bureau", "Añadir al Escritorio"},
	/* kShowLabel           */ {"Show:", "보기:", "表示:", "Mostra:", "Afficher :", "Mostrar:"},
	/* kShowAll             */ {"All packages", "모든 패키지", "すべてのパッケージ", "Tutti i pacchetti", "Tous les paquets", "Todos los paquetes"},
	/* kShowInstalled       */ {"Installed", "설치됨", "インストール済み", "Installati", "Installés", "Instalados"},
	/* kShowUpdates         */ {"Updates (%d)", "업데이트 (%d)", "アップデート (%d)", "Aggiornamenti (%d)", "Mises à jour (%d)", "Actualizaciones (%d)"},
	/* kUpdate              */ {"Update", "업데이트", "アップデート", "Aggiorna", "Mettre à jour", "Actualizar"},
	/* kUpdatingShort       */ {"Updating...", "업데이트 중...", "アップデート中...", "Aggiornamento...", "Mise à jour...", "Actualizando..."},
	/* kUpdating            */ {"Updating %s...", "%s 업데이트 중...", "%sをアップデート中...", "Aggiornamento di %s...", "Mise à jour de %s...", "Actualizando %s..."},
	/* kUpdatedDone         */ {"%s: updated.", "%s: 업데이트됨.", "%s: アップデート完了。", "%s: aggiornato.", "%s : mis à jour.", "%s: actualizado."},
	/* kUpdateBadge         */ {"update", "업데이트", "アップデート", "aggiornamento", "mise à jour", "actualización"},
	/* kUpdateAll           */ {"Update all (%d)", "모두 업데이트 (%d)", "すべてアップデート (%d)", "Aggiorna tutto (%d)", "Tout mettre à jour (%d)", "Actualizar todo (%d)"},
	/* kCheckingUpdates     */ {"Checking for updates...", "업데이트 확인 중...", "アップデートを確認中...", "Ricerca aggiornamenti...", "Recherche de mises à jour...", "Buscando actualizaciones..."},
	/* kUpdatesAvailable    */ {"%d updates available", "업데이트 %d개", "アップデート %d件", "%d aggiornamenti disponibili", "%d mises à jour disponibles", "%d actualizaciones disponibles"},
	/* kUpToDate            */ {"everything installed is up to date", "설치된 패키지는 모두 최신", "インストール済みはすべて最新", "tutto ciò che è installato è aggiornato", "tout ce qui est installé est à jour", "todo lo instalado está actualizado"},
	/* kInstalledVersion    */ {"Installed version: %s", "설치된 버전: %s", "インストール済みのバージョン: %s", "Versione installata: %s", "Version installée : %s", "Versión instalada: %s"},
	/* kAvailableVersion    */ {"Available version: %s", "새 버전: %s", "新しいバージョン: %s", "Versione disponibile: %s", "Version disponible : %s", "Versión disponible: %s"},
	/* kMenuCheckUpdates    */ {"Check for Updates", "업데이트 확인", "アップデートを確認", "Cerca aggiornamenti", "Rechercher des mises à jour", "Buscar actualizaciones"},
	/* kMenuBundles         */ {"Bundles", "추천 묶음", "おすすめセット", "Raccolte", "Sélections", "Selecciones"},
	/* kMenuBundlesEmpty    */ {"No bundles for this architecture", "이 아키텍처용 묶음 없음", "このアーキテクチャ用のセットはありません", "Nessuna raccolta per questa architettura", "Aucune sélection pour cette architecture", "No hay selecciones para esta arquitectura"},
	/* kBundleToInstall     */ {"To install (%d):", "설치할 패키지 (%d개):", "インストールするもの (%d):", "Da installare (%d):", "À installer (%d) :", "Por instalar (%d):"},
	/* kBundleAlreadyInstalled */ {"Already installed (%d):", "이미 설치됨 (%d개):", "インストール済み (%d):", "Già installati (%d):", "Déjà installés (%d) :", "Ya instalados (%d):"},
	/* kBundleAllInstalled  */ {"Everything in this bundle is already installed.", "이 묶음의 패키지는 모두 설치되어 있습니다.", "このセットはすべてインストール済みです。", "Tutto il contenuto di questa raccolta è già installato.", "Tout le contenu de cette sélection est déjà installé.", "Todo lo de esta selección ya está instalado."},
	/* kBundleInstallButton */ {"Install all", "모두 설치", "すべてインストール", "Installa tutto", "Tout installer", "Instalar todo"},
	/* kOKButton            */ {"OK", "확인", "OK", "OK", "OK", "Aceptar"},
	/* kAddingRepo          */ {"Adding the repository %s...", "%s 저장소를 추가하는 중...", "リポジトリ %s を追加中...", "Aggiunta del repository %s...", "Ajout du dépôt %s...", "Añadiendo el repositorio %s..."},
	/* kSigChecking         */ {"Checking the repository signature...", "저장소 서명 확인 중...", "リポジトリの署名を確認中...", "Verifica della firma del repository...", "Vérification de la signature du dépôt...", "Comprobando la firma del repositorio..."},
	/* kSigVerified         */ {"Repository signature verified", "저장소 서명 확인됨", "リポジトリの署名を確認済み", "Firma del repository verificata", "Signature du dépôt vérifiée", "Firma del repositorio verificada"},
	/* kSigFailed           */ {"Repository signature check failed", "저장소 서명 확인 실패", "リポジトリの署名を確認できません", "Verifica della firma del repository non riuscita", "Échec de la vérification de la signature du dépôt", "Falló la comprobación de la firma del repositorio"},
	/* kSigFailedAlert      */ {"The package repository %s could not be verified:\n%s\n\nNothing was installed or changed.", "패키지 저장소 %s을(를) 검증할 수 없습니다:\n%s\n\n아무것도 설치하거나 변경하지 않았습니다.", "パッケージリポジトリ %s を検証できませんでした:\n%s\n\n何もインストール・変更していません。", "Impossibile verificare il repository di pacchetti %s:\n%s\n\nNon è stato installato né modificato nulla.", "Le dépôt de paquets %s n'a pas pu être vérifié :\n%s\n\nRien n'a été installé ni modifié.", "No se pudo verificar el repositorio de paquetes %s:\n%s\n\nNo se ha instalado ni cambiado nada."},
	/* kSigReasonDownload   */ {"Its signed package list (SHA256SUMS) could not be downloaded.", "서명된 패키지 목록(SHA256SUMS)을 내려받을 수 없습니다.", "署名付きパッケージ一覧 (SHA256SUMS) をダウンロードできませんでした。", "Impossibile scaricare l'elenco firmato dei pacchetti (SHA256SUMS).", "Sa liste de paquets signée (SHA256SUMS) n'a pas pu être téléchargée.", "No se pudo descargar su lista de paquetes firmada (SHA256SUMS)."},
	/* kSigReasonSignature  */ {"Its package list is not signed with the R AppMarket key.", "패키지 목록이 R AppMarket 키로 서명되어 있지 않습니다.", "パッケージ一覧が R AppMarket の鍵で署名されていません。", "L'elenco dei pacchetti non è firmato con la chiave di R AppMarket.", "Sa liste de paquets n'est pas signée avec la clé de R AppMarket.", "Su lista de paquetes no está firmada con la clave de R AppMarket."},
	/* kSigReasonIndex      */ {"The package index pkgman would use is not the signed one, even after a refresh.", "pkgman이 사용할 패키지 색인이 새로 고친 뒤에도 서명된 것과 다릅니다.", "pkgman が使うパッケージインデックスが、更新後も署名されたものと一致しません。", "L'indice dei pacchetti che pkgman userebbe non è quello firmato, nemmeno dopo un aggiornamento.", "L'index des paquets que pkgman utiliserait n'est pas celui qui est signé, même après une actualisation.", "El índice de paquetes que usaría pkgman no es el firmado, ni siquiera tras actualizar."},
	/* kSigReasonFile       */ {"The downloaded %s does not match the signed package list.", "내려받은 %s이(가) 서명된 패키지 목록과 일치하지 않습니다.", "ダウンロードした %s が署名付きパッケージ一覧と一致しません。", "Il file scaricato %s non corrisponde all'elenco firmato dei pacchetti.", "Le fichier téléchargé %s ne correspond pas à la liste de paquets signée.", "El archivo descargado %s no coincide con la lista de paquetes firmada."},
	/* kStopped             */ {"%s: not changed.", "%s: 변경하지 않음.", "%s: 変更していません。", "%s: nessuna modifica.", "%s : aucun changement.", "%s: sin cambios."},
	/* kSigChangedDuringUpdate */ {"The package index changed while pkgman was updating and is no longer the signed one. Check the installed packages with verify-repo.sh (see the README).", "pkgman이 업데이트하는 동안 패키지 색인이 바뀌었고, 바뀐 색인은 서명된 것이 아닙니다. 설치된 패키지를 verify-repo.sh(README 참고)로 확인하세요.", "pkgman の更新中にパッケージインデックスが変わり、署名されたものではなくなりました。インストール済みのパッケージを verify-repo.sh (README 参照) で確認してください。", "L'indice dei pacchetti è cambiato mentre pkgman aggiornava e non è più quello firmato. Controlla i pacchetti installati con verify-repo.sh (vedi il README).", "L'index des paquets a changé pendant la mise à jour par pkgman et n'est plus celui qui est signé. Vérifiez les paquets installés avec verify-repo.sh (voir le README).", "El índice de paquetes cambió mientras pkgman actualizaba y ya no es el firmado. Compruebe los paquetes instalados con verify-repo.sh (vea el README)."},
	/* kPlanChecking        */ {"Checking what pkgman would change...", "pkgman이 바꿀 내용을 확인하는 중...", "pkgman が行う変更を確認中...", "Verifica delle modifiche che pkgman farebbe...", "Vérification des changements que pkgman ferait...", "Comprobando qué cambiaría pkgman..."},
	/* kGuardRefused        */ {"R AppMarket stopped this change. Besides what you asked for, pkgman would also make these changes, which can leave the system unable to start:\n\n%s\n\nNothing was changed.", "R AppMarket이 이 변경을 중단했습니다. 요청한 것 외에도 pkgman이 다음 변경을 하게 되며, 이는 시스템이 시작되지 않게 만들 수 있습니다:\n\n%s\n\n아무것도 변경하지 않았습니다.", "R AppMarket はこの変更を中止しました。要求したもの以外に pkgman が次の変更も行うため、システムが起動しなくなるおそれがあります:\n\n%s\n\n何も変更していません。", "R AppMarket ha fermato questa modifica. Oltre a ciò che hai chiesto, pkgman farebbe anche queste modifiche, che possono impedire l'avvio del sistema:\n\n%s\n\nNon è stato modificato nulla.", "R AppMarket a arrêté ce changement. En plus de ce que vous avez demandé, pkgman ferait aussi ces changements, qui peuvent empêcher le système de démarrer :\n\n%s\n\nRien n'a été modifié.", "R AppMarket detuvo este cambio. Además de lo que pidió, pkgman también haría estos cambios, que pueden impedir que el sistema arranque:\n\n%s\n\nNo se ha cambiado nada."},
	/* kGuardNoPlan         */ {"pkgman could not work out the changes, so nothing was changed:\n\n%s", "pkgman이 변경 내용을 계산하지 못해 아무것도 변경하지 않았습니다:\n\n%s", "pkgman が変更内容を決められなかったため、何も変更していません:\n\n%s", "pkgman non è riuscito a calcolare le modifiche, quindi non è stato modificato nulla:\n\n%s", "pkgman n'a pas pu déterminer les changements, rien n'a donc été modifié :\n\n%s", "pkgman no pudo determinar los cambios, así que no se ha cambiado nada:\n\n%s"},
	/* kRevert              */ {"Revert to %s", "%s(으)로 되돌리기", "%s に戻す", "Ripristina %s", "Revenir à %s", "Volver a %s"},
	/* kRevertButton        */ {"Revert", "되돌리기", "元に戻す", "Ripristina", "Revenir", "Volver"},
	/* kReverting           */ {"Reverting %s...", "%s 되돌리는 중...", "%sを元に戻しています...", "Ripristino di %s...", "Retour à la version précédente de %s...", "Volviendo a la versión anterior de %s..."},
	/* kRevertingShort      */ {"Reverting...", "되돌리는 중...", "戻しています...", "Ripristino...", "Retour...", "Volviendo..."},
	/* kRevertedDone        */ {"%s: reverted to the previous version.", "%s: 이전 버전으로 되돌렸습니다.", "%s: 以前のバージョンに戻しました。", "%s: ripristinata la versione precedente.", "%s : version précédente rétablie.", "%s: se ha vuelto a la versión anterior."},
	/* kRevertQuestion      */ {"Revert %s from version %s to %s?\n\nThe system kept this older package when it was replaced; it is installed again in place of the current one.", "%s을(를) 버전 %s에서 %s(으)로 되돌릴까요?\n\n교체될 때 시스템이 보관해 둔 이전 패키지를 현재 패키지 대신 다시 설치합니다.", "%s をバージョン %s から %s に戻しますか?\n\n置き換えられたときにシステムが保管していた以前のパッケージを、現在のものの代わりに再びインストールします。", "Ripristinare %s dalla versione %s alla %s?\n\nIl sistema ha conservato questo pacchetto precedente quando è stato sostituito; viene reinstallato al posto di quello attuale.", "Ramener %s de la version %s à la %s ?\n\nLe système a conservé ce paquet plus ancien lorsqu'il a été remplacé ; il est réinstallé à la place de l'actuel.", "¿Volver %s de la versión %s a la %s?\n\nEl sistema conservó este paquete anterior cuando fue sustituido; se instala de nuevo en lugar del actual."},
	/* kPreviousVersion     */ {"Previous version kept by the system: %s", "시스템이 보관한 이전 버전: %s", "システムが保管している以前のバージョン: %s", "Versione precedente conservata dal sistema: %s", "Version précédente conservée par le système : %s", "Versión anterior conservada por el sistema: %s"},
	/* kCouldNotReachBecause */ {"Could not reach the repository: %s", "저장소에 연결할 수 없습니다: %s", "リポジトリに接続できませんでした: %s", "Impossibile raggiungere il repository: %s", "Impossible de joindre le dépôt : %s", "No se pudo contactar con el repositorio: %s"},
	/* kCauseNoCurl         */ {"curl was not found", "curl을 찾을 수 없음", "curl が見つかりません", "curl non trovato", "curl introuvable", "no se encontró curl"},
	/* kCauseDNS            */ {"the server name could not be resolved (DNS)", "서버 이름을 확인할 수 없음(DNS)", "サーバー名を解決できません (DNS)", "impossibile risolvere il nome del server (DNS)", "le nom du serveur n'a pas pu être résolu (DNS)", "no se pudo resolver el nombre del servidor (DNS)"},
	/* kCauseTLS            */ {"the secure connection failed (TLS/certificate -- is the clock right?)", "보안 연결 실패(TLS/인증서 -- 시계가 맞는지 확인하세요)", "安全な接続に失敗しました (TLS/証明書 -- 時計は合っていますか?)", "connessione sicura non riuscita (TLS/certificato -- l'orologio è giusto?)", "la connexion sécurisée a échoué (TLS/certificat -- l'horloge est-elle à l'heure ?)", "falló la conexión segura (TLS/certificado -- ¿está bien la hora?)"},
	/* kCauseNetwork        */ {"no connection (no network, or it timed out)", "연결 안 됨(네트워크 없음 또는 시간 초과)", "接続できません (ネットワークなし、またはタイムアウト)", "nessuna connessione (rete assente o tempo scaduto)", "pas de connexion (pas de réseau, ou délai dépassé)", "sin conexión (no hay red o se agotó el tiempo)"},
	/* kCauseHTTP           */ {"the server answered with HTTP error %s", "서버가 HTTP 오류 %s(으)로 응답함", "サーバーが HTTP エラー %s を返しました", "il server ha risposto con l'errore HTTP %s", "le serveur a répondu par l'erreur HTTP %s", "el servidor respondió con el error HTTP %s"},
	/* kCauseOther          */ {"curl failed (exit status %s)", "curl 실패(종료 코드 %s)", "curl が失敗しました (終了コード %s)", "curl non riuscito (codice di uscita %s)", "échec de curl (code de sortie %s)", "curl falló (código de salida %s)"},
	/* kSigReasonNoOpenssl  */ {"openssl was not found, so the signature cannot be checked.", "openssl을 찾을 수 없어 서명을 확인할 수 없습니다.", "openssl が見つからないため、署名を確認できません。", "openssl non trovato: impossibile verificare la firma.", "openssl est introuvable, la signature ne peut donc pas être vérifiée.", "No se encontró openssl, así que no se puede comprobar la firma."},
	/* kSigNoOpenssl        */ {"Signature not checked: openssl not found", "서명 확인 불가: openssl 없음", "署名を確認できません: openssl がありません", "Firma non verificata: openssl non trovato", "Signature non vérifiée : openssl introuvable", "Firma sin comprobar: no se encontró openssl"},
	/* kAlreadyNewer        */ {"%s %s is already installed, newer than the repository's %s.", "%s %s이(가) 이미 설치되어 있으며, 저장소의 %s보다 최신입니다.", "%s %s はすでにインストールされており、リポジトリの %s より新しいバージョンです。", "%s %s è già installato ed è più recente della versione %s del repository.", "%s %s est déjà installé, plus récent que la version %s du dépôt.", "%s %s ya está instalado y es más reciente que la versión %s del repositorio."},
	/* kAlreadySame         */ {"%s %s is already installed, the same version as the repository's.", "%s %s이(가) 이미 설치되어 있으며, 저장소와 같은 버전입니다.", "%s %s はすでにインストールされており、リポジトリと同じバージョンです。", "%s %s è già installato, nella stessa versione del repository.", "%s %s est déjà installé, dans la même version que le dépôt.", "%s %s ya está instalado, en la misma versión que el repositorio."},
	/* kNothingChanged      */ {"Nothing was changed.", "아무것도 변경하지 않았습니다.", "何も変更していません。", "Non è stato modificato nulla.", "Rien n'a été modifié.", "No se ha cambiado nada."},
	/* kGuardCrashed        */ {"pkgman crashed before it could work out the changes, so nothing was changed:\n\n%s", "pkgman이 변경 내용을 계산하기 전에 비정상 종료되어 아무것도 변경하지 않았습니다:\n\n%s", "pkgman が変更内容を決める前に異常終了したため、何も変更していません:\n\n%s", "pkgman si è interrotto in modo anomalo prima di calcolare le modifiche, quindi non è stato modificato nulla:\n\n%s", "pkgman s'est arrêté brutalement avant de déterminer les changements, rien n'a donc été modifié :\n\n%s", "pkgman terminó de forma anómala antes de determinar los cambios, así que no se ha cambiado nada:\n\n%s"},
	/* kSigVerifiedBackup   */ {"Repository signature verified (backup key)", "저장소 서명 확인됨(백업 키)", "リポジトリの署名を確認済み (予備の鍵)", "Firma del repository verificata (chiave di riserva)", "Signature du dépôt vérifiée (clé de secours)", "Firma del repositorio verificada (clave de reserva)"},
	/* kMenuHistory         */ {"History", "기록", "履歴", "Cronologia", "Historique", "Historial"},
	/* kHistoryWindowTitle  */ {"R AppMarket history", "R AppMarket 기록", "R AppMarket の履歴", "Cronologia di R AppMarket", "Historique de R AppMarket", "Historial de R AppMarket"},
	/* kHistoryRevertButton */ {"Revert to before this", "이 변경 이전으로 되돌리기", "この変更の前に戻す", "Ripristina a prima di questa modifica", "Revenir à avant ce changement", "Volver a antes de este cambio"},
	/* kHistoryEmpty        */ {"No changes recorded yet.", "아직 기록된 변경이 없습니다.", "記録された変更はまだありません。", "Nessuna modifica registrata finora.", "Aucun changement enregistré pour l'instant.", "Todavía no hay cambios registrados."},
	/* kHistoryResultOK     */ {"done", "완료", "完了", "fatto", "fait", "hecho"},
	/* kHistoryResultFailed */ {"failed", "실패", "失敗", "non riuscito", "échec", "falló"},
	/* kHistoryResultRefused */ {"not changed", "변경 안 함", "変更なし", "non modificato", "non modifié", "sin cambios"},
	/* kHistoryNotInstalled */ {"not installed", "설치 안 됨", "未インストール", "non installato", "non installé", "no instalado"},
	/* kHistoryNoKeptFile   */ {"The system did not keep %s %s, so this change cannot be reverted here.", "시스템이 %s %s을(를) 보관하지 않아 여기서 이 변경을 되돌릴 수 없습니다.", "システムが %s %s を保管していないため、ここではこの変更を元に戻せません。", "Il sistema non ha conservato %s %s, quindi qui non è possibile annullare questa modifica.", "Le système n'a pas conservé %s %s : ce changement ne peut donc pas être annulé ici.", "El sistema no conservó %s %s, así que aquí no se puede deshacer este cambio."},
	/* kHistoryAlreadyThere */ {"%s is already at version %s.", "%s은(는) 이미 버전 %s입니다.", "%s はすでにバージョン %s です。", "%s è già alla versione %s.", "%s est déjà en version %s.", "%s ya está en la versión %s."},
	/* kHistoryNotBefore    */ {"%s was not installed before this change; use Uninstall to remove it.", "%s은(는) 이 변경 전에 설치되어 있지 않았습니다. 제거하려면 [제거]를 사용하세요.", "%s はこの変更の前はインストールされていませんでした。削除するには「アンインストール」を使ってください。", "%s non era installato prima di questa modifica; per rimuoverlo usa Disinstalla.", "%s n'était pas installé avant ce changement ; utilisez Désinstaller pour le retirer.", "%s no estaba instalado antes de este cambio; use Desinstalar para quitarlo."},
	/* kHistoryCanRevert    */ {"The system kept %s %s: \"Revert to before this\" installs it again in place of the current one.", "시스템이 %s %s을(를) 보관하고 있습니다. [이 변경 이전으로 되돌리기]를 누르면 현재 패키지 대신 다시 설치합니다.", "システムが %s %s を保管しています。「この変更の前に戻す」で現在のものの代わりに再びインストールします。", "Il sistema ha conservato %s %s: \"Ripristina a prima di questa modifica\" lo reinstalla al posto di quello attuale.", "Le système a conservé %s %s : « Revenir à avant ce changement » le réinstalle à la place de l'actuel.", "El sistema conservó %s %s: \"Volver a antes de este cambio\" lo instala de nuevo en lugar del actual."},
	/* kHistoryBusy         */ {"Another change is running. Try again when it has finished.", "다른 변경이 진행 중입니다. 끝난 뒤에 다시 시도하세요.", "別の変更を実行中です。終わってからもう一度試してください。", "È in corso un'altra modifica. Riprova quando è terminata.", "Un autre changement est en cours. Réessayez quand il sera terminé.", "Hay otro cambio en curso. Vuelva a intentarlo cuando termine."},
	/* kChangelogTitle      */ {"What's new:", "새로운 점:", "新機能:", "Novità:", "Nouveautés :", "Novedades:"},
	/* kChangelogSigned     */ {"(Checked against the repository's signed list.)", "(저장소의 서명된 목록으로 확인했습니다.)", "(リポジトリの署名付きリストで確認済みです。)", "(Verificato con l'elenco firmato del repository.)", "(Vérifié avec la liste signée du dépôt.)", "(Comprobado con la lista firmada del repositorio.)"},
	/* kInstalledSize       */ {"Installed: %s", "설치 크기: %s", "インストールサイズ: %s", "Installato: %s", "Installé : %s", "Instalado: %s"},
	/* kDownloadSize        */ {"Download: %s", "다운로드: %s", "ダウンロード: %s", "Download: %s", "Téléchargement : %s", "Descarga: %s"},
	/* kRepoBadgeUnsigned   */ {"unsigned", "서명 없음", "署名なし", "non firmato", "non signé", "sin firma"},
	/* kRepoWarnUnsigned    */ {"%s has no signature R AppMarket can check, so nobody can tell whether its packages were altered.", "%s 저장소에는 R AppMarket이 확인할 수 있는 서명이 없습니다. 패키지가 바뀌어 있어도 알 수 없습니다.", "%s には R AppMarket が確認できる署名がありません。パッケージが改ざんされていても分かりません。", "%s non ha una firma che R AppMarket possa verificare: non si può sapere se i suoi pacchetti sono stati alterati.", "%s n'a aucune signature que R AppMarket puisse vérifier : impossible de savoir si ses paquets ont été modifiés.", "%s no tiene ninguna firma que R AppMarket pueda comprobar: no se puede saber si sus paquetes se alteraron."},
	/* kRepoWarnHttp        */ {"%s is reached over plain http: anything between here and the server can change what it sends.", "%s 저장소는 암호화되지 않은 http로 연결됩니다. 서버와 이 컴퓨터 사이에서 내용이 바뀔 수 있습니다.", "%s には暗号化されていない http で接続します。途中で内容が書き換えられる可能性があります。", "%s si raggiunge tramite http non cifrato: qualsiasi punto tra qui e il server può modificare ciò che invia.", "%s est joint en http non chiffré : tout intermédiaire entre ici et le serveur peut modifier ce qu'il envoie.", "%s se alcanza por http sin cifrar: cualquier punto entre aquí y el servidor puede cambiar lo que envía."},
	/* kRepoUseAnyway       */ {"Use this repository anyway?", "그래도 이 저장소를 사용하시겠습니까?", "それでもこのリポジトリを使いますか?", "Usare comunque questo repository?", "Utiliser quand même ce dépôt ?", "¿Usar este repositorio de todos modos?"},
	/* kRepoUseButton       */ {"Use it", "사용", "使う", "Usa", "Utiliser", "Usar"},
	/* kMenuSystemCheck     */ {"System check...", "시스템 점검...", "システムチェック...", "Controllo del sistema...", "Vérification du système...", "Comprobación del sistema..."},
	/* kDoctorWindowTitle   */ {"System check", "시스템 점검", "システムチェック", "Controllo del sistema", "Vérification du système", "Comprobación del sistema"},
	/* kDoctorRunButton     */ {"Check again", "다시 점검", "もう一度チェック", "Controlla di nuovo", "Vérifier à nouveau", "Comprobar de nuevo"},
	/* kDoctorFixButton     */ {"Clean up...", "정리하기...", "整理...", "Riordina...", "Nettoyer...", "Limpiar..."},
	/* kDoctorIgnoreButton  */ {"Ignore...", "무시하기...", "無視...", "Ignora...", "Ignorer...", "Ignorar..."},
	/* kDoctorQuick         */ {"Quick (skip the dependency check)", "빠르게 (의존성 검사 생략)", "クイック (依存関係のチェックを省略)", "Rapido (salta il controllo delle dipendenze)", "Rapide (sans la vérification des dépendances)", "Rápido (sin comprobar dependencias)"},
	/* kDoctorChecking      */ {"Checking the system... %d findings so far", "시스템 점검 중... 지금까지 %d건", "システムをチェック中... これまでに%d件", "Controllo del sistema... %d risultati finora", "Vérification du système... %d résultats pour l'instant", "Comprobando el sistema... %d resultados hasta ahora"},
	/* kDoctorCleaning      */ {"Cleaning up...", "정리하는 중...", "整理中...", "Riordino in corso...", "Nettoyage...", "Limpiando..."},
	/* kDoctorSummary       */ {"Problems: %d, warnings: %d", "문제: %d건, 경고: %d건", "問題: %d件、警告: %d件", "Problemi: %d, avvisi: %d", "Problèmes : %d, avertissements : %d", "Problemas: %d, avisos: %d"},
	/* kDoctorAllClear      */ {"No problems or warnings found.", "문제나 경고가 없습니다.", "問題も警告もありません。", "Nessun problema o avviso.", "Aucun problème ni avertissement.", "No hay problemas ni avisos."},
	/* kDoctorQuickNote     */ {" (quick check)", " (빠른 점검)", " (クイックチェック)", " (controllo rapido)", " (vérification rapide)", " (comprobación rápida)"},
	/* kDoctorStopped       */ {"renku-doctor stopped before it finished (exit status %d).", "renku-doctor가 끝나기 전에 멈췄습니다(종료 코드 %d).", "renku-doctor が最後まで実行されずに止まりました (終了コード %d)。", "renku-doctor si è fermato prima di finire (codice di uscita %d).", "renku-doctor s'est arrêté avant la fin (code de sortie %d).", "renku-doctor se detuvo antes de terminar (código de salida %d)."},
	/* kDoctorMissing       */ {"renku-doctor was not found. It comes with R AppMarket's package (/boot/system/bin/renku-doctor); installing R AppMarket again brings it back.", "renku-doctor를 찾을 수 없습니다. R AppMarket 패키지에 들어 있으므로(/boot/system/bin/renku-doctor) R AppMarket을 다시 설치하면 돌아옵니다.", "renku-doctor が見つかりません。R AppMarket のパッケージに含まれています (/boot/system/bin/renku-doctor)。R AppMarket をインストールし直すと戻ります。", "renku-doctor non trovato. È incluso nel pacchetto di R AppMarket (/boot/system/bin/renku-doctor); reinstallando R AppMarket torna disponibile.", "renku-doctor est introuvable. Il est fourni avec le paquet de R AppMarket (/boot/system/bin/renku-doctor) ; réinstaller R AppMarket le remet en place.", "No se encontró renku-doctor. Viene con el paquete de R AppMarket (/boot/system/bin/renku-doctor); al reinstalar R AppMarket vuelve a estar disponible."},
	/* kDoctorGroupFail     */ {"Problems (%d)", "문제 (%d)", "問題 (%d)", "Problemi (%d)", "Problèmes (%d)", "Problemas (%d)"},
	/* kDoctorGroupWarn     */ {"Warnings (%d)", "경고 (%d)", "警告 (%d)", "Avvisi (%d)", "Avertissements (%d)", "Avisos (%d)"},
	/* kDoctorGroupInfo     */ {"Notes (%d)", "참고 (%d)", "情報 (%d)", "Note (%d)", "Remarques (%d)", "Notas (%d)"},
	/* kDoctorGroupSkip     */ {"Skipped (%d)", "건너뜀 (%d)", "省略 (%d)", "Saltati (%d)", "Non vérifiés (%d)", "Omitidos (%d)"},
	/* kDoctorGroupOK       */ {"Passed (%d)", "정상 (%d)", "正常 (%d)", "Superati (%d)", "Réussis (%d)", "Correctos (%d)"},
	/* kDoctorSelectHint    */ {"Select a line to see what to do about it.", "항목을 선택하면 해결 방법을 보여 줍니다.", "行を選ぶと対処方法が表示されます。", "Seleziona una riga per vedere cosa fare.", "Sélectionnez une ligne pour voir que faire.", "Selecciona una línea para ver qué hacer."},
	/* kDoctorSection       */ {"Section: %s", "구역: %s", "項目: %s", "Sezione: %s", "Section : %s", "Sección: %s"},
	/* kDoctorWhatToDo      */ {"What to do:", "해결 방법:", "対処方法:", "Cosa fare:", "Que faire :", "Qué hacer:"},
	/* kDoctorCanIgnore     */ {"\"Ignore...\" adds %s to renku-doctor's keep list; it is then reported as a note.", "[무시하기...]를 누르면 %s을(를) renku-doctor의 보존 목록(keep)에 추가합니다. 그 뒤로는 참고로만 표시됩니다.", "「無視...」で %s を renku-doctor の keep リストに追加します。以後は情報として表示されます。", "\"Ignora...\" aggiunge %s all'elenco keep di renku-doctor; da allora compare come nota.", "« Ignorer... » ajoute %s à la liste keep de renku-doctor ; il apparaît ensuite comme remarque.", "\"Ignorar...\" añade %s a la lista keep de renku-doctor; después aparece como nota."},
	/* kDoctorCanFix        */ {"\"Clean up...\" can move this into a backup folder (nothing is deleted).", "[정리하기...]로 백업 폴더에 옮길 수 있습니다(지우지 않습니다).", "「整理...」でバックアップフォルダーに移動できます (削除はしません)。", "\"Riordina...\" può spostarlo in una cartella di backup (non elimina nulla).", "« Nettoyer... » peut le déplacer dans un dossier de sauvegarde (rien n'est supprimé).", "\"Limpiar...\" puede moverlo a una carpeta de copia (no se borra nada)."},
	/* kDoctorFixQuestion   */ {"Clean up runs renku-doctor --fix, which moves these into a backup folder; nothing is deleted:\n\n%s\n\nFiles go to ~/renku-doctor-backup/<date-time>/, crash reports to ~/config/settings/renku-doctor/crash-reports/<date>/. A restore.sh in each folder puts them back.", "정리하기는 renku-doctor --fix를 실행해 다음 항목을 백업 폴더로 옮깁니다. 아무것도 지우지 않습니다:\n\n%s\n\n파일은 ~/renku-doctor-backup/<날짜-시각>/, 충돌 보고서는 ~/config/settings/renku-doctor/crash-reports/<날짜>/로 옮겨집니다. 각 폴더의 restore.sh로 원래대로 되돌릴 수 있습니다.", "整理は renku-doctor --fix を実行し、次のものをバックアップフォルダーに移動します。削除はしません:\n\n%s\n\nファイルは ~/renku-doctor-backup/<日付-時刻>/ に、クラッシュレポートは ~/config/settings/renku-doctor/crash-reports/<日付>/ に移ります。各フォルダーの restore.sh で元に戻せます。", "Riordina esegue renku-doctor --fix, che sposta questi elementi in una cartella di backup; non elimina nulla:\n\n%s\n\nI file vanno in ~/renku-doctor-backup/<data-ora>/, i rapporti di crash in ~/config/settings/renku-doctor/crash-reports/<data>/. Uno restore.sh in ogni cartella li rimette a posto.", "Nettoyer lance renku-doctor --fix, qui déplace ces éléments dans un dossier de sauvegarde ; rien n'est supprimé :\n\n%s\n\nLes fichiers vont dans ~/renku-doctor-backup/<date-heure>/, les rapports de plantage dans ~/config/settings/renku-doctor/crash-reports/<date>/. Un restore.sh dans chaque dossier les remet en place.", "Limpiar ejecuta renku-doctor --fix, que mueve esto a una carpeta de copia; no se borra nada:\n\n%s\n\nLos archivos van a ~/renku-doctor-backup/<fecha-hora>/, los informes de fallos a ~/config/settings/renku-doctor/crash-reports/<fecha>/. Un restore.sh en cada carpeta los devuelve a su sitio."},
	/* kDoctorFixShadow     */ {"Older non-packaged file: %s", "오래된 non-packaged 파일: %s", "古い non-packaged ファイル: %s", "File non-packaged più vecchio: %s", "Ancien fichier non-packaged : %s", "Archivo non-packaged más antiguo: %s"},
	/* kDoctorFixTransaction */ {"Leftover of an interrupted install: %s (only if no package tool is running and it did not change in the last hour)", "중단된 설치의 잔여물: %s (패키지 도구가 실행 중이 아니고 최근 한 시간 동안 바뀌지 않았을 때만)", "中断されたインストールの残り: %s (パッケージツールが動いておらず、この1時間に変更がない場合のみ)", "Resto di un'installazione interrotta: %s (solo se nessuno strumento dei pacchetti è in esecuzione e non è cambiato nell'ultima ora)", "Reste d'une installation interrompue : %s (seulement si aucun outil de paquets ne tourne et qu'il n'a pas changé depuis une heure)", "Resto de una instalación interrumpida: %s (solo si no se está ejecutando ninguna herramienta de paquetes y no ha cambiado en la última hora)"},
	/* kDoctorFixReports    */ {"Crash reports on the Desktop: %s", "데스크탑의 충돌 보고서: %s", "デスクトップのクラッシュレポート: %s", "Rapporti di crash sulla Scrivania: %s", "Rapports de plantage sur le Bureau : %s", "Informes de fallos en el Escritorio: %s"},
	/* kDoctorFixGo         */ {"Clean up", "정리하기", "整理する", "Riordina", "Nettoyer", "Limpiar"},
	/* kDoctorFixMoved      */ {"Moved %d item(s); nothing was deleted. They are in:", "%d개 항목을 옮겼습니다. 지운 것은 없습니다. 옮긴 위치:", "%d件を移動しました。削除したものはありません。移動先:", "Spostati %d elementi; non è stato eliminato nulla. Si trovano in:", "%d élément(s) déplacé(s) ; rien n'a été supprimé. Ils sont dans :", "Se movieron %d elementos; no se borró nada. Están en:"},
	/* kDoctorFixUndo       */ {"To put them back, run in Terminal:", "되돌리려면 Terminal에서 실행하세요:", "元に戻すには Terminal で実行してください:", "Per rimetterli a posto, esegui nel Terminale:", "Pour les remettre en place, lancez dans le Terminal :", "Para devolverlos a su sitio, ejecuta en Terminal:"},
	/* kDoctorFixNothing    */ {"Nothing was moved.", "옮긴 것이 없습니다.", "何も移動していません。", "Non è stato spostato nulla.", "Rien n'a été déplacé.", "No se movió nada."},
	/* kDoctorFixNotMoved   */ {"Not moved:", "옮기지 않음:", "移動しなかったもの:", "Non spostati:", "Non déplacés :", "No movidos:"},
	/* kDoctorIgnoreQuestion */ {"Add this line to the keep list renku-doctor reads?\n\n%s\n\nFile: %s\n\nrenku-doctor then reports it as a note, and Clean up never moves it. To undo, delete the line from that file.", "renku-doctor가 읽는 보존 목록(keep)에 이 줄을 추가할까요?\n\n%s\n\n파일: %s\n\n그 뒤로 renku-doctor는 이 항목을 참고로만 표시하고, 정리하기도 옮기지 않습니다. 되돌리려면 그 파일에서 이 줄을 지우세요.", "renku-doctor が読む keep リストにこの行を追加しますか?\n\n%s\n\nファイル: %s\n\n以後 renku-doctor はこれを情報として表示し、整理でも移動しません。元に戻すには、そのファイルからこの行を削除してください。", "Aggiungere questa riga all'elenco keep letto da renku-doctor?\n\n%s\n\nFile: %s\n\nrenku-doctor la riporterà come nota e Riordina non la sposterà mai. Per annullare, elimina la riga da quel file.", "Ajouter cette ligne à la liste keep que lit renku-doctor ?\n\n%s\n\nFichier : %s\n\nrenku-doctor le signalera ensuite comme remarque, et Nettoyer ne le déplacera jamais. Pour annuler, supprimez la ligne de ce fichier.", "¿Añadir esta línea a la lista keep que lee renku-doctor?\n\n%s\n\nArchivo: %s\n\nrenku-doctor lo mostrará como nota y Limpiar nunca lo moverá. Para deshacerlo, borra la línea de ese archivo."},
	/* kDoctorIgnoreGo      */ {"Ignore", "무시하기", "無視する", "Ignora", "Ignorer", "Ignorar"},
	/* kDoctorIgnoreFailed  */ {"Could not write %s.", "%s에 쓸 수 없습니다.", "%s に書き込めませんでした。", "Impossibile scrivere %s.", "Impossible d'écrire %s.", "No se pudo escribir %s."},
	/* kDoctorOutput        */ {"Other output:", "기타 출력:", "その他の出力:", "Altro output:", "Autre sortie :", "Otra salida:"},
	/* kRepoNotice          */ {"Notice from %s (signed by the repository):", "%s의 공지 (저장소 서명 확인됨):", "%s からのお知らせ (リポジトリの署名で確認済み):", "Avviso da %s (firmato dal repository):", "Avis de %s (signé par le dépôt) :", "Aviso de %s (firmado por el repositorio):"},
	/* kMenuDiskUsage       */ {"Disk usage...", "디스크 사용량...", "ディスク使用量...", "Uso del disco...", "Utilisation du disque...", "Uso del disco..."},
	/* kDiskWindowTitle     */ {"Disk usage", "디스크 사용량", "ディスク使用量", "Uso del disco", "Utilisation du disque", "Uso del disco"},
	/* kDiskMeasuring       */ {"Measuring installed packages and their data...", "설치된 패키지와 데이터 크기를 재는 중...", "インストール済みパッケージとそのデータを測定中...", "Misurazione dei pacchetti installati e dei loro dati...", "Mesure des paquets installés et de leurs données...", "Midiendo los paquetes instalados y sus datos..."},
	/* kDiskSummary         */ {"%s in all: packages %s, settings %s, cache %s", "모두 %s: 패키지 %s, 설정 %s, 캐시 %s", "合計 %s: パッケージ %s、設定 %s、キャッシュ %s", "In tutto %s: pacchetti %s, impostazioni %s, cache %s", "En tout %s : paquets %s, réglages %s, cache %s", "En total %s: paquetes %s, ajustes %s, caché %s"},
	/* kDiskFreeSpace       */ {"Free space:", "남은 공간:", "空き容量:", "Spazio libero:", "Espace libre :", "Espacio libre:"},
	/* kDiskVolume          */ {"%s: %s free of %s", "%s: %s 남음 (전체 %s)", "%s: 空き %s (全体 %s)", "%s: %s liberi su %s", "%s : %s libres sur %s", "%s: %s libres de %s"},
	/* kDiskColName         */ {"Package", "패키지", "パッケージ", "Pacchetto", "Paquet", "Paquete"},
	/* kDiskColFile         */ {"Package file", "패키지 파일", "パッケージファイル", "File pacchetto", "Fichier paquet", "Archivo"},
	/* kDiskColSettings     */ {"Settings", "설정", "設定", "Impostazioni", "Réglages", "Ajustes"},
	/* kDiskColCache        */ {"Cache", "캐시", "キャッシュ", "Cache", "Cache", "Caché"},
	/* kDiskColLastUsed     */ {"Last used", "마지막 사용", "最終使用", "Ultimo uso", "Dernière utilisation", "Último uso"},
	/* kDiskTagSystem       */ {"system", "시스템", "システム", "sistema", "système", "sistema"},
	/* kDiskTagSelf         */ {"this app", "이 앱", "このアプリ", "questa app", "cette app", "esta app"},
	/* kDiskTagHome         */ {"user", "사용자", "ユーザー", "utente", "utilisateur", "usuario"},
	/* kDiskTagLeftover     */ {"not installed", "설치 안 됨", "未インストール", "non installato", "non installé", "no instalado"},
	/* kDiskUsedRecent      */ {"recent #%d", "최근 %d번째", "最近 %d番目", "recente n. %d", "récent n° %d", "reciente n.º %d"},
	/* kDiskUsedData        */ {"%s (data)", "%s (데이터)", "%s (データ)", "%s (dati)", "%s (données)", "%s (datos)"},
	/* kDiskUsedPackage     */ {"%s (package)", "%s (패키지)", "%s (パッケージ)", "%s (pacchetto)", "%s (paquet)", "%s (paquete)"},
	/* kDiskUsedUnknown     */ {"unknown", "알 수 없음", "不明", "sconosciuto", "inconnu", "desconocido"},
	/* kDiskSourceRecent    */ {"Last used: number %d in the recent applications list (the registrar keeps an order, no times).", "마지막 사용: 최근 실행한 앱 목록의 %d번째 (registrar는 순서만 기록하고 시각은 기록하지 않습니다).", "最終使用: 最近使ったアプリの一覧で%d番目 (registrar は順番だけを記録し、時刻は記録しません)。", "Ultimo uso: n. %d nell'elenco delle applicazioni recenti (il registrar tiene l'ordine, non gli orari).", "Dernière utilisation : n° %d dans la liste des applications récentes (le registrar garde l'ordre, pas les heures).", "Último uso: n.º %d en la lista de aplicaciones recientes (el registrar guarda el orden, no las horas)."},
	/* kDiskSourceDataToo   */ {"Its settings or cache last changed on %s.", "설정이나 캐시가 마지막으로 바뀐 날: %s.", "設定かキャッシュの最終変更日: %s。", "Impostazioni o cache modificate l'ultima volta il %s.", "Réglages ou cache modifiés pour la dernière fois le %s.", "Sus ajustes o caché cambiaron por última vez el %s."},
	/* kDiskSourceData      */ {"Last used: not in the recent applications list; its settings or cache last changed on %s.", "마지막 사용: 최근 실행한 앱 목록에 없습니다. 설정이나 캐시가 마지막으로 바뀐 날: %s.", "最終使用: 最近使ったアプリの一覧にはありません。設定かキャッシュの最終変更日: %s。", "Ultimo uso: non è nell'elenco delle applicazioni recenti; impostazioni o cache modificate l'ultima volta il %s.", "Dernière utilisation : absente de la liste des applications récentes ; réglages ou cache modifiés pour la dernière fois le %s.", "Último uso: no está en la lista de aplicaciones recientes; sus ajustes o caché cambiaron por última vez el %s."},
	/* kDiskSourcePackage   */ {"Last used: unknown (not in the recent applications list, no known settings); the package file was installed or updated on %s.", "마지막 사용: 알 수 없음 (최근 실행한 앱 목록에 없고 알려진 설정도 없음). 패키지 파일을 설치하거나 업데이트한 날: %s.", "最終使用: 不明 (最近使ったアプリの一覧になく、既知の設定もありません)。パッケージファイルのインストールまたは更新日: %s。", "Ultimo uso: sconosciuto (non è tra le applicazioni recenti, nessuna impostazione nota); file del pacchetto installato o aggiornato il %s.", "Dernière utilisation : inconnue (absente des applications récentes, aucun réglage connu) ; fichier du paquet installé ou mis à jour le %s.", "Último uso: desconocido (no está entre las aplicaciones recientes ni tiene ajustes conocidos); archivo del paquete instalado o actualizado el %s."},
	/* kDiskSourceUnknown   */ {"Last used: unknown.", "마지막 사용: 알 수 없음.", "最終使用: 不明。", "Ultimo uso: sconosciuto.", "Dernière utilisation : inconnue.", "Último uso: desconocido."},
	/* kDiskDetailFile      */ {"Package file: %s (%s)", "패키지 파일: %s (%s)", "パッケージファイル: %s (%s)", "File del pacchetto: %s (%s)", "Fichier du paquet : %s (%s)", "Archivo del paquete: %s (%s)"},
	/* kDiskDetailSettings  */ {"Settings (%s):", "설정 (%s):", "設定 (%s):", "Impostazioni (%s):", "Réglages (%s) :", "Ajustes (%s):"},
	/* kDiskDetailCache     */ {"Cache (%s):", "캐시 (%s):", "キャッシュ (%s):", "Cache (%s):", "Cache (%s) :", "Caché (%s):"},
	/* kDiskDetailNotThere  */ {"not there", "없음", "なし", "assente", "absent", "no existe"},
	/* kDiskDetailUnknownData */ {"No settings or cache paths are known for this package. Only paths an app's own code is known to write are counted; nothing is guessed from its name.", "이 패키지의 설정이나 캐시 경로는 알려져 있지 않습니다. 앱 코드가 실제로 쓰는 것으로 확인된 경로만 셉니다. 이름으로 추측하지 않습니다.", "このパッケージの設定やキャッシュの場所は分かっていません。アプリのコードが書き込むと確認できた場所だけを数え、名前から推測はしません。", "Per questo pacchetto non si conoscono percorsi di impostazioni o cache. Si contano solo i percorsi che il codice dell'app scrive di sicuro; niente viene dedotto dal nome.", "Aucun emplacement de réglages ou de cache n'est connu pour ce paquet. Seuls les emplacements que le code de l'app écrit de façon avérée sont comptés ; rien n'est deviné d'après le nom.", "No se conocen rutas de ajustes ni de caché para este paquete. Solo se cuentan las rutas que el propio código de la app escribe con seguridad; nada se deduce del nombre."},
	/* kDiskProtectedSystem */ {"A system package: it cannot be removed here.", "시스템 패키지: 여기서 제거할 수 없습니다.", "システムパッケージ: ここでは削除できません。", "Pacchetto di sistema: non si può rimuovere da qui.", "Paquet système : impossible de le supprimer ici.", "Paquete del sistema: no se puede quitar desde aquí."},
	/* kDiskProtectedSelf   */ {"R AppMarket itself: it does not remove itself or its own settings.", "R AppMarket 자신: 자기 자신이나 자신의 설정은 지우지 않습니다.", "R AppMarket 自身: 自分自身や自分の設定は削除しません。", "R AppMarket stesso: non rimuove sé stesso né le proprie impostazioni.", "R AppMarket lui-même : il ne se supprime pas, ni ses propres réglages.", "El propio R AppMarket: no se quita a sí mismo ni sus ajustes."},
	/* kDiskLeftoverNote    */ {"Not installed: this is what it left behind.", "설치되어 있지 않음: 제거 후 남은 데이터입니다.", "インストールされていません: 削除後に残ったデータです。", "Non installato: è ciò che ha lasciato.", "Non installé : ce sont les données qu'il a laissées.", "No instalado: son los datos que dejó."},
	/* kDiskInHome          */ {"In ~/config/packages (installed for this user).", "~/config/packages에 있음 (이 사용자용으로 설치됨).", "~/config/packages にあります (このユーザー用にインストール)。", "In ~/config/packages (installato per questo utente).", "Dans ~/config/packages (installé pour cet utilisateur).", "En ~/config/packages (instalado para este usuario)."},
	/* kDiskRefreshButton   */ {"Measure again", "다시 재기", "再測定", "Misura di nuovo", "Mesurer à nouveau", "Medir de nuevo"},
	/* kDiskClearCacheButton */ {"Clear cache...", "캐시 비우기...", "キャッシュを消去...", "Svuota cache...", "Vider le cache...", "Vaciar caché..."},
	/* kDiskDeleteSettingsButton */ {"Delete settings...", "설정 삭제...", "設定を削除...", "Elimina impostazioni...", "Supprimer les réglages...", "Borrar ajustes..."},
	/* kDiskUninstallButton */ {"Uninstall...", "제거...", "アンインストール...", "Disinstalla...", "Désinstaller...", "Desinstalar..."},
	/* kDiskClearCacheQuestion */ {"Clear the cache of %s (%s)?\n\n%s\n\nOnly these cache files are deleted; its settings stay. The app downloads or makes them again as it needs them.", "%s의 캐시(%s)를 비울까요?\n\n%s\n\n이 캐시 파일만 지우며 설정은 그대로 둡니다. 앱이 필요할 때 다시 내려받거나 만듭니다.", "%s のキャッシュ (%s) を消去しますか?\n\n%s\n\n削除するのはこれらのキャッシュファイルだけで、設定はそのままです。アプリが必要に応じて再びダウンロードまたは作成します。", "Svuotare la cache di %s (%s)?\n\n%s\n\nVengono eliminati solo questi file di cache; le impostazioni restano. L'app li scarica o li ricrea quando servono.", "Vider le cache de %s (%s) ?\n\n%s\n\nSeuls ces fichiers de cache sont supprimés ; ses réglages restent. L'app les télécharge ou les recrée au besoin.", "¿Vaciar la caché de %s (%s)?\n\n%s\n\nSolo se borran estos archivos de caché; sus ajustes se quedan. La app los vuelve a descargar o crear cuando los necesita."},
	/* kDiskClearCacheGo    */ {"Clear cache", "캐시 비우기", "キャッシュを消去", "Svuota cache", "Vider le cache", "Vaciar caché"},
	/* kDiskDeleteSettingsQuestion */ {"Delete the settings of %s (%s) for good?\n\n%s\n\nThis deletes its preferences and whatever else it keeps there: accounts, logins, notes, history. Nothing is moved to a backup, and it cannot be undone.", "%s의 설정(%s)을 완전히 삭제할까요?\n\n%s\n\n환경설정과 그 안에 보관한 모든 것(계정, 로그인, 메모, 기록)을 지웁니다. 백업으로 옮기지 않으며 되돌릴 수 없습니다.", "%s の設定 (%s) を完全に削除しますか?\n\n%s\n\n環境設定と、そこに保存されているもの (アカウント、ログイン、メモ、履歴) をすべて削除します。バックアップには移さず、元に戻せません。", "Eliminare definitivamente le impostazioni di %s (%s)?\n\n%s\n\nVengono eliminate le preferenze e tutto ciò che vi conserva: account, accessi, note, cronologia. Niente viene spostato in un backup e non si può annullare.", "Supprimer définitivement les réglages de %s (%s) ?\n\n%s\n\nCela supprime ses préférences et tout ce qu'il y garde : comptes, connexions, notes, historique. Rien n'est déplacé dans une sauvegarde et c'est irréversible.", "¿Borrar para siempre los ajustes de %s (%s)?\n\n%s\n\nSe borran sus preferencias y todo lo que guarda allí: cuentas, inicios de sesión, notas, historial. No se mueve nada a una copia y no se puede deshacer."},
	/* kDiskDeleteSettingsGo */ {"Delete settings", "설정 삭제", "設定を削除", "Elimina impostazioni", "Supprimer les réglages", "Borrar ajustes"},
	/* kDiskUninstallQuestion */ {"Uninstall %s (%s)?\n\npkgman removes it, after the same plan check as Uninstall in the main window; progress shows there. Its settings and cache stay on the disk: Clear cache... and Delete settings... remove them, each on its own.", "%s(%s)을(를) 제거할까요?\n\n메인 창의 제거 버튼과 같은 계획 검사를 거친 뒤 pkgman이 제거하며, 진행 상황은 메인 창에 나옵니다. 설정과 캐시는 디스크에 남습니다. [캐시 비우기...]와 [설정 삭제...]로 따로 지울 수 있습니다.", "%s (%s) をアンインストールしますか?\n\nメインウィンドウのアンインストールと同じ計画チェックの後、pkgman が削除します。進行状況はメインウィンドウに表示されます。設定とキャッシュはディスクに残ります。「キャッシュを消去...」と「設定を削除...」でそれぞれ削除できます。", "Disinstallare %s (%s)?\n\nLo rimuove pkgman, dopo lo stesso controllo del piano di Disinstalla nella finestra principale, dove compare l'avanzamento. Impostazioni e cache restano sul disco: Svuota cache... ed Elimina impostazioni... le rimuovono, ciascuno a parte.", "Désinstaller %s (%s) ?\n\npkgman le supprime, après la même vérification du plan que Désinstaller dans la fenêtre principale, où s'affiche la progression. Ses réglages et son cache restent sur le disque : Vider le cache... et Supprimer les réglages... les suppriment, chacun séparément.", "¿Desinstalar %s (%s)?\n\nLo quita pkgman, tras la misma comprobación del plan que Desinstalar en la ventana principal, donde se ve el progreso. Sus ajustes y su caché se quedan en el disco: Vaciar caché... y Borrar ajustes... los quitan, cada uno por separado."},
	/* kDiskQuitFirst       */ {"%s is running. Quit it first, then try again.", "%s이(가) 실행 중입니다. 먼저 종료한 뒤 다시 시도하세요.", "%s が実行中です。先に終了してから、もう一度試してください。", "%s è in esecuzione. Chiudilo prima, poi riprova.", "%s est en cours d'exécution. Quittez-le d'abord, puis réessayez.", "%s se está ejecutando. Ciérralo primero y vuelve a intentarlo."},
	/* kDiskDeleted         */ {"%s: deleted %s.", "%s: %s 삭제함.", "%s: %s を削除しました。", "%s: eliminati %s.", "%s : %s supprimés.", "%s: borrados %s."},
	/* kDiskDeleteFailed    */ {"Some items could not be deleted:\n%s", "일부 항목을 지우지 못했습니다:\n%s", "一部の項目を削除できませんでした:\n%s", "Alcuni elementi non sono stati eliminati:\n%s", "Certains éléments n'ont pas pu être supprimés :\n%s", "No se pudieron borrar algunos elementos:\n%s"},
	/* kDiskBusy            */ {"R AppMarket is already installing or removing something. Try again when it has finished.", "R AppMarket이 이미 다른 설치나 제거를 하고 있습니다. 끝난 뒤 다시 시도하세요.", "R AppMarket は別のインストールまたは削除を実行中です。終わってからもう一度試してください。", "R AppMarket sta già installando o rimuovendo qualcosa. Riprova quando ha finito.", "R AppMarket installe ou supprime déjà quelque chose. Réessayez quand ce sera terminé.", "R AppMarket ya está instalando o quitando algo. Vuelve a intentarlo cuando termine."},
	/* kDiskUninstalling    */ {"Uninstalling %s... (progress in the main window)", "%s 제거 중... (진행 상황은 메인 창에)", "%s をアンインストール中... (進行状況はメインウィンドウに)", "Disinstallazione di %s... (avanzamento nella finestra principale)", "Désinstallation de %s... (progression dans la fenêtre principale)", "Desinstalando %s... (progreso en la ventana principal)"},
	/* kDiskSelectHint      */ {"Select a package to see where its space goes. Only settings and cache paths known to belong to an app are counted.", "패키지를 선택하면 공간을 어디에 쓰는지 보여 줍니다. 앱의 것으로 확인된 설정과 캐시 경로만 셉니다.", "パッケージを選ぶと、容量の内訳が表示されます。アプリのものと確認できた設定とキャッシュの場所だけを数えます。", "Seleziona un pacchetto per vedere dove va il suo spazio. Si contano solo i percorsi di impostazioni e cache che appartengono di sicuro a un'app.", "Sélectionnez un paquet pour voir où va son espace. Seuls les emplacements de réglages et de cache qui appartiennent à coup sûr à une app sont comptés.", "Selecciona un paquete para ver en qué se va su espacio. Solo se cuentan las rutas de ajustes y caché que pertenecen con seguridad a una app."},
	/* kDiskNeededBySystem  */ {"Needed by the system packages: it cannot be removed here.", "시스템 패키지가 필요로 하는 패키지: 여기서 제거할 수 없습니다.", "システムパッケージが必要とするパッケージ: ここでは削除できません。", "Serve ai pacchetti di sistema: non si può rimuovere da qui.", "Requis par les paquets système : impossible de le supprimer ici.", "Lo necesitan los paquetes del sistema: no se puede quitar desde aquí."},
	/* kDiskNeededBy        */ {"Needed by %s: uninstalling it would remove them too, so uninstall those first.", "%s이(가) 이 패키지를 필요로 합니다. 제거하면 그것들도 함께 지워지므로 먼저 그것들을 제거하세요.", "%s がこのパッケージを必要としています。削除するとそれらも一緒に消えるため、先にそれらをアンインストールしてください。", "Serve a %s: disinstallarlo rimuoverebbe anche quelli, quindi disinstalla prima quelli.", "Requis par %s : le désinstaller les supprimerait aussi, désinstallez-les donc d'abord.", "Lo necesita %s: desinstalarlo los quitaría también, así que desinstálalos primero."},
};

static const char* kLanguageCodes[6] = {"en", "ko", "ja", "it", "fr", "es"};

static int sLanguageIndex = -1;

inline int
DetectLanguageIndex()
{
	BMessage preferred;
	if (BLocaleRoster::Default()->GetPreferredLanguages(&preferred) == B_OK) {
		BString lang;
		for (int32 i = 0; preferred.FindString("language", i, &lang) == B_OK; i++) {
			for (int l = 1; l < 6; l++) {
				if (lang.IFindFirst(kLanguageCodes[l]) == 0)
					return l;
			}
		}
	}
	return 0; // English
}

// 0 = en, 1 = ko, 2 = ja, 3 = it, 4 = fr, 5 = es (kLanguageCodes).
inline int
LanguageIndex()
{
	if (sLanguageIndex < 0)
		sLanguageIndex = DetectLanguageIndex();
	return sLanguageIndex;
}

inline const char*
T(StringKey key)
{
	return kTable[key][LanguageIndex()];
}

inline BString
TF(StringKey key, const char* arg)
{
	BString result(T(key));
	BString placeholder("%s");
	result.ReplaceFirst(placeholder, arg);
	return result;
}

inline BString
TFInt(StringKey key, int value)
{
	BString result(T(key));
	BString valueStr;
	valueStr << value;
	result.ReplaceFirst("%d", valueStr);
	return result;
}

// Replaces the first two "%s" placeholders, in order (the same rule as
// TFInt2 for every translation).
inline BString
TF2(StringKey key, const char* arg1, const char* arg2)
{
	BString result(T(key));
	result.ReplaceFirst("%s", arg1);
	result.ReplaceFirst("%s", arg2);
	return result;
}

inline BString
TF3(StringKey key, const char* arg1, const char* arg2, const char* arg3)
{
	BString result(TF2(key, arg1, arg2));
	result.ReplaceFirst("%s", arg3);
	return result;
}

// Replaces the first two "%d" placeholders, in order. Every translation of
// a two-placeholder key is written so its first %d is value1 and its
// second is value2, even where the language's own word order would put
// the numbers the other way round -- see kPackagesCountCapped.
inline BString
TFInt2(StringKey key, int value1, int value2)
{
	BString result(T(key));
	BString v1;
	v1 << value1;
	result.ReplaceFirst("%d", v1);
	BString v2;
	v2 << value2;
	result.ReplaceFirst("%d", v2);
	return result;
}

} // namespace rappmarket

#endif // RAPPMARKET_STRINGS_H
