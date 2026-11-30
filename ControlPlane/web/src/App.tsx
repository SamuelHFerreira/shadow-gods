import { useEffect, useState } from "react";
import { api, ApiError } from "./api";
import LoginPage from "./pages/LoginPage";
import BalancePage from "./pages/BalancePage";
import NpcsPage from "./pages/NpcsPage";
import DesignPage from "./pages/design/DesignPage";

type AuthState = "checking" | "in" | "out";
type Tab = "balance" | "npcs" | "design";

export default function App() {
  const [auth, setAuth] = useState<AuthState>("checking");
  const [tab, setTab] = useState<Tab>("balance");

  useEffect(() => {
    // No dedicated "whoami" endpoint - probe an admin-only route to detect
    // whether an existing session cookie is still valid on page load.
    api
      .listNpcs()
      .then(() => setAuth("in"))
      .catch((err) => setAuth(err instanceof ApiError && err.status === 401 ? "out" : "out"));
  }, []);

  async function handleLogout() {
    await api.logout().catch(() => undefined);
    setAuth("out");
  }

  if (auth === "checking") {
    return <p className="muted" style={{ padding: "1.25rem" }}>Loading...</p>;
  }

  if (auth === "out") {
    return <LoginPage onLoggedIn={() => setAuth("in")} />;
  }

  return (
    <>
      <header className="topbar">
        <h1>Shadow Gods - Control Plane</h1>
        <button className="secondary" onClick={() => void handleLogout()}>
          Sign out
        </button>
      </header>
      <nav className="tabs">
        <button className={tab === "balance" ? "active" : ""} onClick={() => setTab("balance")}>
          Balance
        </button>
        <button className={tab === "npcs" ? "active" : ""} onClick={() => setTab("npcs")}>
          NPCs
        </button>
        <button className={tab === "design" ? "active" : ""} onClick={() => setTab("design")}>
          Design Engine
        </button>
      </nav>
      <main className={tab === "design" ? "wide" : ""}>
        {tab === "balance" && <BalancePage />}
        {tab === "npcs" && <NpcsPage />}
        {tab === "design" && <DesignPage />}
      </main>
    </>
  );
}
