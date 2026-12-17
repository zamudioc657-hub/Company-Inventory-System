// Client-side navigation. Controls which page is displayed inside the shell
// (index.html) without reloading the document, so switching pages is fast and
// the bridge connection stays alive.
//
// Pages are HTML fragments in /pages plus a script that registers a module:
//     App.registerPage("products", { mount(root) { ... }, unmount() { ... } });
// Routes use the URL hash:  #/dashboard, #/products, ...
(function () {
    // `fragment` = implemented page to load.
    const ROUTES = [
        { id: "system-overview", label: "System overview", section: "Overview", fragment: "/pages/system-overview.html", permission: "dashboard.view" },
        { id: "dashboard", label: "Dashboard", section: "Overview", fragment: "/pages/dashboard.html" },
        { id: "products", label: "Products", section: "Inventory", fragment: "/pages/products.html" },
        { id: "business-records", label: "Business records", section: "Business record management", fragment: "/pages/products.html", permission: "products.view", roles: ["admin"] },
        { id: "categories", label: "Categories", section: "Inventory", fragment: "/pages/categories.html" },
        { id: "suppliers", label: "Suppliers", section: "Inventory", fragment: "/pages/suppliers.html" },
        { id: "stock-movements", label: "Stock movements", section: "Inventory", fragment: "/pages/stock-movements.html", permission: "inventory.manage", roles: ["admin", "super_admin"] },
        { id: "firearms", label: "Firearm registry", section: "Inventory", fragment: "/pages/firearms.html", permission: "firearms.manage", roles: ["super_admin", "admin"] },
        { id: "purchase-orders", label: "Purchase orders", section: "Inventory", fragment: "/pages/purchase-orders.html", permission: "purchases.manage", roles: ["admin"] },
        { id: "transactions", label: "Inventory transactions", section: "Inventory", fragment: "/pages/transactions.html" },
        { id: "customers", label: "Customers & range transactions", section: "Operations", fragment: "/pages/customers.html", permission: "customers.manage", roles: ["admin", "super_admin"] },
        { id: "reports", label: "Reports", section: "Operations", fragment: "/pages/reports.html" },
        { id: "print-export", label: "Print & export", section: "Operations", fragment: "/pages/reports.html", permission: "reports.view", roles: ["admin"] },
        { id: "assignments", label: "Work assignments", section: "Operations", fragment: "/pages/assignments.html", permission: "assignments.manage", roles: ["super_admin", "admin"] },
        { id: "audit-logs", label: "Audit log", section: "System protection & records", fragment: "/pages/audit-logs.html", permission: "audit.view" },
        { id: "backup-recovery", label: "Backup & recovery", section: "System protection & records", fragment: "/pages/backup-recovery.html", permission: "backup.manage", roles: ["super_admin"] },
        { id: "system-health", label: "System health", section: "System protection & records", fragment: "/pages/system-health.html", permission: "system.health.view", roles: ["super_admin"] },
        { id: "system-settings", label: "General settings", section: "Administration", fragment: "/pages/system-settings.html", permission: "system.config.manage" },
        { id: "users", label: "User management", section: "Administration", fragment: "/pages/users.html", permission: "users.manage" },
        { id: "user-accounts", label: "User accounts", section: "Access & account control", fragment: "/pages/users.html", permission: "users.manage" },
        { id: "access-review", label: "Access review", section: "Access & account control", fragment: "/pages/access-review.html", permission: "users.manage", roles: ["super_admin"] },
        { id: "roles-permissions", label: "Roles & permissions", section: "Access & account control", fragment: "/pages/roles-permissions.html", permission: "roles.manage" },
        { id: "database-settings", label: "Database settings", section: "System configuration", fragment: "/pages/database-settings.html", permission: "system.health.view" },
        { id: "system-preferences", label: "System preferences", section: "System configuration", fragment: "/pages/system-preferences.html", permission: "system.config.manage" },
        { id: "staff-dashboard", label: "My work", section: "Overview", fragment: "/pages/staff-dashboard.html", permission: "staff.dashboard.view", roles: ["staff"] },
        { id: "assigned-records", label: "Assigned records", section: "Assigned work", fragment: "/pages/assigned-records.html", permission: "staff.assignments.view", roles: ["staff"] },
        { id: "search-records", label: "Search records", section: "Assigned work", fragment: "/pages/search-records.html", permission: "staff.records.search", roles: ["staff"] },
        { id: "authorized-tasks", label: "Authorized tasks", section: "Assigned work", fragment: "/pages/authorized-tasks.html", permission: "staff.assignments.complete", roles: ["staff"] },
        { id: "staff-reports", label: "Records & reports", section: "Records & reports", fragment: "/pages/staff-reports.html", permission: "staff.reports.view", roles: ["staff"] },
        { id: "notifications", label: "Notifications", section: "Account", fragment: "/pages/notifications.html" },
        { id: "my-account", label: "My account", section: "Account", fragment: "/pages/my-account.html" },
    ];
    const DEFAULT_ROUTE = "dashboard";
    const ROLE_NAVIGATION = {
        // Menus follow the approved sitemaps for each role.
        super_admin: [
            "system-overview", "user-accounts",
            "roles-permissions", "access-review", "audit-logs",
            "backup-recovery", "system-health", "system-settings",
            "database-settings", "system-preferences", "assignments",
            "firearms", "stock-movements", "transactions", "customers",
            "notifications", "my-account"
        ],
        admin: [
            "dashboard", "business-records", "suppliers", "categories",
            "stock-movements", "transactions", "customers", "purchase-orders", "firearms", "reports", "print-export", "assignments",
            "users", "system-settings", "notifications", "my-account"
        ],
        // Staff work only through the assignment workflow; the company-wide
        // inventory pages are not part of their navigation or permissions.
        staff: [
            "staff-dashboard", "assigned-records", "search-records",
            "authorized-tasks", "staff-reports", "notifications", "my-account"
        ]
    };

    const modules = {};          // page id -> { mount, unmount }
    const fragmentCache = new Map();
    let current = null;          // { route, module }
    let renderToken = 0;         // ignores results of superseded navigations
    let activePermissions = [];
    let activeRole = null;
    let defaultRoute = DEFAULT_ROUTE;
    let companyName = "Company Inventory System";

    const el = {
        nav: () => document.getElementById("sidebarNav"),
        title: () => document.getElementById("pageTitle"),
        content: () => document.getElementById("content")
    };

    function routeFromHash() {
        const id = location.hash.replace(/^#\/?/, "");
        return ROUTES.find((r) => r.id === id) || null;
    }

    function navigateTo(page) {
        if (!ROUTES.some((r) => r.id === page)) {
            console.warn("Unknown page:", page);
            page = DEFAULT_ROUTE;
        }
        if (location.hash === "#/" + page) {
            render(); // same page: refresh it
        } else {
            location.hash = "#/" + page;
        }
    }

    function registerPage(id, module) {
        modules[id] = module;
    }

    function buildSidebar() {
        const nav = el.nav();
        nav.replaceChildren();

        // The active role's sitemap is the source of ordering: walk it in
        // declared order, resolve each id against ROUTES, and skip anything
        // unknown or not permitted.
        const routesById = new Map(ROUTES.map((r) => [r.id, r]));
        const roleRoutes = ROLE_NAVIGATION[activeRole] || [];

        let section = null;
        for (const routeId of roleRoutes) {
            const route = routesById.get(routeId);
            if (!route || !canAccessRoute(route)) {
                continue;
            }
            if (route.section !== section) {
                section = route.section;
                const heading = document.createElement("div");
                heading.className = "nav-section";
                heading.textContent = section;
                nav.appendChild(heading);
            }

            const a = document.createElement("a");
            a.href = "#/" + route.id;
            a.dataset.route = route.id;
            a.className = "nav-link";
            a.textContent = route.label;

            nav.appendChild(a);
        }
    }

    function canAccessRoute(route) {
        const roleRoutes = ROLE_NAVIGATION[activeRole];
        return Boolean(roleRoutes &&
            roleRoutes.includes(route.id) &&
            (!route.roles || route.roles.includes(activeRole)) &&
            (!route.permission ||
                activePermissions.includes(route.permission)));
    }

    function markActive(route) {
        for (const a of el.nav().querySelectorAll(".nav-link")) {
            const active = a.dataset.route === route.id;
            a.classList.toggle("active", active);
            if (active) a.setAttribute("aria-current", "page");
            else a.removeAttribute("aria-current");
        }
        el.title().textContent = route.label;
        document.title = route.label + " - " + companyName;
    }

    async function loadFragment(url) {
        if (fragmentCache.has(url)) return fragmentCache.get(url);
        const response = await fetch(url);
        if (!response.ok) throw new Error(`Could not load ${url} (${response.status}).`);
        const html = await response.text();
        fragmentCache.set(url, html);
        return html;
    }

    function message(className, text) {
        const div = document.createElement("div");
        div.className = className;
        div.textContent = text;
        return div;
    }

    async function render() {
        let route = routeFromHash() || ROUTES.find((r) => r.id === DEFAULT_ROUTE);
        if (!canAccessRoute(route)) {
            route = ROUTES.find((r) => r.id === defaultRoute);
            location.replace("#/" + defaultRoute);
        }
        const token = ++renderToken;
        const content = el.content();

        if (current && current.module && current.module.unmount) {
            try { current.module.unmount(); } catch (e) { console.error(e); }
        }
        current = null;

        markActive(route);

        content.replaceChildren(message("status-line", "Loading..."));

        let html;
        try {
            html = await loadFragment(route.fragment);
        } catch (error) {
            if (token === renderToken) {
                content.replaceChildren(message("error-banner", error.message));
            }
            return;
        }
        if (token !== renderToken) return; // user already went elsewhere

        // The fragment is a trusted local file shipped with the application.
        content.innerHTML = html;

        const module = modules[route.id];
        current = { route, module };
        if (module && module.mount) {
            try {
                module.mount(content);
            } catch (error) {
                console.error(error);
                content.replaceChildren(
                    message("error-banner", "This page failed to start: " + error.message));
            }
        }
        content.scrollTop = 0;
    }

    // Rebuilds the sidebar from the current permissions and re-validates the
    // current route; if it is no longer permitted, render() redirects.
    function refreshNavigation() {
        if (!activeRole) return;
        buildSidebar();
        const route = routeFromHash();
        if (route && !canAccessRoute(route)) {
            render();
        } else if (route) {
            markActive(route);
        }
    }

    // Re-reads the session from the backend (which checks the database) and
    // updates the frontend permissions. Only rebuilds when something changed.
    let refreshInFlight = null;
    function refreshPermissions() {
        if (refreshInFlight) return refreshInFlight;
        refreshInFlight = (async () => {
            try {
                const session = await InventoryBridge.send({
                    action: "get_current_session"
                });
                const next = Array.isArray(session.user.permissions)
                    ? session.user.permissions : [];
                const changed = session.user.role !== activeRole ||
                    next.length !== activePermissions.length ||
                    next.some((p) => !activePermissions.includes(p));
                if (changed) {
                    activePermissions = next;
                    if (session.user.role !== activeRole) {
                        window.App.setRole(session.user.role);
                    }
                    refreshNavigation();
                }
                return changed;
            } catch (error) {
                console.error("Could not refresh permissions.", error);
                return false;
            } finally {
                refreshInFlight = null;
            }
        })();
        return refreshInFlight;
    }

    function start() {
        buildSidebar();
        window.addEventListener("hashchange", render);
        // Keep the sidebar consistent with the backend: refresh when the
        // window regains focus and whenever the backend rejects an action.
        window.addEventListener("focus", refreshPermissions);
        window.addEventListener("focus", () => window.App.refreshNotificationCount());
        document.addEventListener("visibilitychange", () => {
            if (!document.hidden) refreshPermissions();
        });
        window.addEventListener("inventory:unauthorized", refreshPermissions);
        if (!routeFromHash()) {
            // Sets the hash, which triggers render() via hashchange.
            location.replace("#/" + defaultRoute);
        } else {
            render();
        }
    }

    window.App = {
        routes: ROUTES,
        registerPage,
        navigateTo,
        setPermissions(permissions) {
            activePermissions = Array.isArray(permissions) ? permissions : [];
        },
        refreshNavigation,
        refreshPermissions,
        setRole(role) {
            if (!Object.prototype.hasOwnProperty.call(ROLE_NAVIGATION, role)) {
                throw new Error("Unsupported account role.");
            }
            activeRole = role;
            defaultRoute = role === "super_admin"
                ? "system-overview"
                : role === "staff" ? "staff-dashboard" : "dashboard";
        },
        hasPermission(permission) {
            return activePermissions.includes(permission);
        },
        async refreshNotificationCount() {
            const button = document.getElementById("notificationButton");
            const count = document.getElementById("notificationCount");
            if (!button || button.hidden) return;
            try {
                const result = await InventoryBridge.send({
                    action: "get_notification_count"
                });
                const unread = Number(result.unreadCount) || 0;
                count.textContent = unread > 99 ? "99+" : String(unread);
                count.hidden = unread === 0;
                button.setAttribute(
                    "aria-label",
                    unread === 1 ? "Notifications, 1 unread"
                        : `Notifications, ${unread} unread`);
            } catch (error) {
                console.error("Could not refresh notification count.", error);
            }
        },
        setSystemPreferences(preferences) {
            if (!preferences || typeof preferences !== "object") return;
            document.documentElement.dataset.theme =
                preferences.theme === "dark" ? "dark" : "system";
        },
        setCompanyName(name) {
            if (typeof name !== "string" || !name.trim()) return;
            companyName = name.trim();
            document.querySelector(".sidebar-brand").textContent = companyName;
            const route = routeFromHash();
            if (route) document.title = route.label + " - " + companyName;
        },
        start
    };
    window.navigateTo = navigateTo;
})();
