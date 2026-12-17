(function () {
    const $ = (id) => document.getElementById(id);

    const form = $("loginForm");
    const username = $("username");
    const password = $("password");
    const button = $("signInButton");
    const banner = $("loginMessage");

    function setFieldError(input, errorEl, text) {
        errorEl.textContent = text;
        errorEl.hidden = !text;
        input.classList.toggle("invalid", Boolean(text));
        input.setAttribute("aria-invalid", text ? "true" : "false");
    }

    function validate() {
        const userMissing = username.value.trim() === "";
        const passMissing = password.value === "";

        setFieldError(username, $("usernameError"),
            userMissing ? "Please enter your username." : "");
        setFieldError(password, $("passwordError"),
            passMissing ? "Please enter your password." : "");

        if (userMissing) username.focus();
        else if (passMissing) password.focus();

        return !userMissing && !passMissing;
    }

    function setLoading(loading) {
        button.disabled = loading;
        username.disabled = loading;
        password.disabled = loading;
        button.textContent = loading ? "Signing you in..." : "Sign in";
    }

    async function authenticate(userName, secret) {
        return InventoryBridge.send({
            action: "login",
            data: { username: userName, password: secret }
        });
    }

    form.addEventListener("submit", async (event) => {
        event.preventDefault();
        banner.hidden = true;

        if (!validate()) return;

        setLoading(true);
        try {
            const result = await authenticate(username.value.trim(), password.value);
            sessionStorage.setItem("inventorySessionToken", result.sessionToken);
            location.href = "/index.html";
        } catch (error) {
            banner.textContent = error.message;
            banner.hidden = false;
        } finally {
            setLoading(false);
            password.value = "";
        }
    });

    username.addEventListener("input", () =>
        setFieldError(username, $("usernameError"), ""));
    password.addEventListener("input", () =>
        setFieldError(password, $("passwordError"), ""));

    username.focus();
})();
