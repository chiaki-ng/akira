#include "consoles/register_flow.hpp"

namespace akira::consoles {

RegisterFlow::Stage RegisterFlow::stage(int index)
{
    switch (index) {
        case 1: return Stage::Account;
        case 2: return Stage::Console;
        case 3: return Stage::Connect;
        default: return Stage::Finish;
    }
}

void RegisterFlow::beginPin()
{
    m_registering = true;
}

void RegisterFlow::stopped()
{
    m_registering = false;
}

RegisterFlow::Notice RegisterFlow::pinEnded(Host::PairingOutcome outcome)
{
    m_registering = false;
    switch (outcome) {
        case Host::PairingOutcome::Paired: return Notice::Success;
        case Host::PairingOutcome::Canceled: return Notice::Canceled;
        case Host::PairingOutcome::WrongPin: return Notice::WrongPin;
        case Host::PairingOutcome::UnknownAccount: return Notice::UnknownAccount;
        case Host::PairingOutcome::Refused:
        case Host::PairingOutcome::Failed: break;
    }
    return Notice::Failed;
}

std::optional<RegisterFlow::Refusal> RegisterFlow::pinRefused(const RegisterStart& result)
{
    if (result)
        return std::nullopt;
    m_registering = false;
    switch (result.error()) {
        case RegisterRefusal::accountId: return Refusal::AccountId;
        case RegisterRefusal::onlineId: return Refusal::OnlineId;
        case RegisterRefusal::consoleType: return Refusal::ConsoleType;
        case RegisterRefusal::invalidPin: return Refusal::Pin;
        case RegisterRefusal::holepunch:
        case RegisterRefusal::noThread: break;
    }
    return Refusal::Failed;
}

bool RegisterFlow::beginInternet()
{
    if (m_registering)
        return false;
    m_registering = true;
    m_canceled = false;
    return true;
}

bool RegisterFlow::internetStarted(const RegisterStart& result)
{
    if (result)
        return true;
    m_registering = false;
    return false;
}

void RegisterFlow::userCanceled()
{
    m_canceled = true;
}

RegisterFlow::InternetEnd RegisterFlow::internetEnded(Host::PairingOutcome outcome)
{
    m_registering = false;
    if (outcome == Host::PairingOutcome::Paired)
        return InternetEnd::Success;
    if (outcome == Host::PairingOutcome::Canceled || m_canceled)
        return InternetEnd::Quiet;
    return InternetEnd::FallBackToPin;
}

}
