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
