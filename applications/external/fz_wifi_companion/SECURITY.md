# Security policy

Report vulnerabilities through GitHub private vulnerability reporting when it is
enabled, or contact the repository owner privately. Include the affected revision,
impact and a minimal example using synthetic data. Do not put credentials, private
network identifiers, packet captures or operational logs in a public issue.

The main branch is the development baseline. The workflows define the automated
checks: secret detection, workflow/Python linting and applicable dependency audits.
Host simulations do not establish device, radio or SD-card reliability.

Public Actions logs and artifacts can be publicly accessible. Secret reports use
redaction, but redaction is not permission to upload sensitive input. Use synthetic
fixtures only. Never run untrusted pull requests on personal or self-hosted runners.
