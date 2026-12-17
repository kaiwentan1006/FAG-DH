/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#include "dh/utils/dh_process_protection.h"

#include "dh/settings/dh_settings.h"

#ifdef Q_OS_WIN
#include <windows.h>
#include <sddl.h>
#endif // Q_OS_WIN

namespace DHProcessProtection {
namespace {

#ifdef Q_OS_WIN

void ProtectMemory() {
	// SY: the system keeps full access.
	// OW: "owner rights" replace the implicit rights of the owner, so
	// a process of the same user can't take WRITE_DAC and undo this.
	// 0x00101001 = SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION
	//            | PROCESS_TERMINATE: wait for, look at and end the app.
	// Administrators can still get in with the debug privilege.
	constexpr auto kDescriptor = L"D:P(A;;GA;;;SY)(A;;0x00101001;;;OW)";
	auto descriptor = PSECURITY_DESCRIPTOR(nullptr);
	if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
			kDescriptor,
			SDDL_REVISION_1,
			&descriptor,
			nullptr)) {
		LOG(("DH Process Protection: Bad descriptor, error %1."
			).arg(GetLastError()));
		return;
	}
	if (!SetKernelObjectSecurity(
			GetCurrentProcess(),
			DACL_SECURITY_INFORMATION,
			descriptor)) {
		LOG(("DH Process Protection: SetKernelObjectSecurity failed, "
			"error %1.").arg(GetLastError()));
	}
	LocalFree(descriptor);
}

using SetPolicy = BOOL(WINAPI*)(PROCESS_MITIGATION_POLICY, PVOID, SIZE_T);

[[nodiscard]] SetPolicy ResolveSetPolicy() {
	// Windows 8 and later, resolved at runtime.
	const auto kernel = GetModuleHandleW(L"kernel32.dll");
	return kernel
		? reinterpret_cast<SetPolicy>(
			GetProcAddress(kernel, "SetProcessMitigationPolicy"))
		: nullptr;
}

template <typename Policy>
void SetMitigation(
		SetPolicy method,
		PROCESS_MITIGATION_POLICY type,
		Policy policy,
		const char *name) {
	if (!method(type, &policy, sizeof(policy))) {
		LOG(("DH Process Protection: %1 failed, error %2."
			).arg(name).arg(GetLastError()));
	}
}

void BlockUntrustedDlls(SetPolicy method) {
	auto policy = PROCESS_MITIGATION_IMAGE_LOAD_POLICY();
	policy.NoRemoteImages = 1;
	policy.NoLowMandatoryLabelImages = 1;
	policy.PreferSystem32Images = 1;
	SetMitigation(method, ProcessImageLoadPolicy, policy, "Image load");
}

void BlockLegacyHooks(SetPolicy method) {
	auto policy = PROCESS_MITIGATION_EXTENSION_POINT_DISABLE_POLICY();
	policy.DisableExtensionPoints = 1;
	SetMitigation(
		method,
		ProcessExtensionPointDisablePolicy,
		policy,
		"Extension points");
}

#endif // Q_OS_WIN

} // namespace

void Apply() {
#ifdef Q_OS_WIN
	using namespace DHSettings::JsonSettings;
	if (GetBool(u"protect_process_memory"_q)) {
		ProtectMemory();
	}
	if (const auto method = ResolveSetPolicy()) {
		if (GetBool(u"block_untrusted_dlls"_q)) {
			BlockUntrustedDlls(method);
		}
		if (GetBool(u"block_legacy_hooks"_q)) {
			BlockLegacyHooks(method);
		}
	}
#endif // Q_OS_WIN
}

bool Supported() {
#ifdef Q_OS_WIN
	return true;
#else // Q_OS_WIN
	return false;
#endif // Q_OS_WIN
}

} // namespace DHProcessProtection
